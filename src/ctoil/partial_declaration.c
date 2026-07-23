#include "partial_declaration.h"

#include <stdlib.h>
#include <string.h>
#include "malloc_tracked.h"

#define printf tokenizer_printf

// Partial declarations are a fast lookahead classifier.  They do not build AST
// nodes directly; they capture enough spelling to let the semanticizer choose
// which full parser should consume the statement.

//
// factory 
//

void partial_declaration_initialize(partial_declaration* partial_declaration) {
	if (partial_declaration != NULL) {
		partial_declaration->dereference_count = 0;
		partial_declaration->type_name[0] = '\0';
		partial_declaration->variable_name[0] = '\0';
		partial_declaration->operator[0] = '\0';
		partial_declaration->has_enum = 0;
		partial_declaration->has_struct = 0;
		partial_declaration->has_union = 0;
		partial_declaration->is_function = 0;
	}
}

int partial_declaration_concat(partial_declaration* partial_declaration, char* type_name, char* variable_name) {
	if (partial_declaration == NULL) return 0;
	if (type_name != NULL) {
		size_t current_len = strlen(partial_declaration->type_name);
		size_t add_len = strlen(type_name);
		size_t space_len = (current_len > 0) ? 1 : 0;
		if (current_len + space_len + add_len >= MAX_FULL_NAME_LENGTH) return 0;
		// concat the type name
		if (current_len > 0) strcat_s(partial_declaration->type_name, MAX_FULL_NAME_LENGTH, " ");
		strcat_s(partial_declaration->type_name, MAX_FULL_NAME_LENGTH, type_name);
	}
	if (variable_name != NULL) {
		if (strlen(variable_name) >= MAX_FULL_NAME_LENGTH) return 0;
		// copy the variable name
		strcpy_s(partial_declaration->variable_name, MAX_FULL_NAME_LENGTH, variable_name);
	}
	return 1;
}

int partial_declaration_trim_type_name(partial_declaration* partial_declaration) {
	// the variable name is added to both the type_name and variable, trim it off of the type_name
	if (partial_declaration == NULL) return 0;
	int len = (int)strlen(partial_declaration->type_name) - 1;
	// find the last ' ' and terminate the type_name
	while (len > 0 && partial_declaration->type_name[len] != ' ') len--;
	if (len >= 0) {
		partial_declaration->type_name[len] = '\0';
		return 1;
	}

	return 0;
}

int partial_declaration_clear_variable_name(partial_declaration* partial_declaration) {
	// the variable name is added to both the type_name and variable, trim it off of the variable_name
	if (partial_declaration == NULL) return 0;
	partial_declaration->variable_name[0] = '\0';
	return 1;
}

int partial_declaration_clear_type_name(partial_declaration* partial_declaration) {
	// the type name is added to both the type_name and variable, trim it off of the type_name
	if (partial_declaration == NULL) return 0;
	partial_declaration->type_name[0] = '\0';
	return 1;
}

partial_declaration_type partial_declaration_parse(partial_declaration* partial_declaration, tokenizer_token* token) {
	// types of supported structures
	// function pointer declarations
	//   <type, ...>* identifier(...);
	//   <type, ...> (*identifier)(...);
	// variable declarations
	//   <type, ...> identifier;
	//   <type, ...> identifier =
	//   <type, ...> identifier, ...
	//   <type, ...> identifier[###] ... 
	//   <type, ...> identifier->identifier = ...
	// 	 <type, ...> identifier.identifier = ...
	// type declarations
	//   <struct/enum/union,type, ...> identifier {
	// function declarations
	//   <type,...> identifier(...) {
	// expressions declarations
	//   *identifier = ...
	//   identifier = ...
	//   identifier->identifier = ...
	//   identifier.identifier = ...
	//   identifier++;
	//   --identifier;
	//   *identifier ...
	//   *(&identifier) ...
	//   (*identifier) ...
	// not supported
	//  __try, __except, _asm

	if (partial_declaration == NULL) return partial_declaration_type_invalid;

	// Control-flow keywords are unambiguous and can be returned without scanning ahead.
	// first token check
	switch (token->token) {
	case KEYWORD_IF:
		return partial_declaration_type_if;
	case KEYWORD_CONTINUE:
		return partial_declaration_type_continue;
	case KEYWORD_BREAK:
		return partial_declaration_type_break;
	case KEYWORD_RETURN:
		return partial_declaration_type_return;
	case KEYWORD_GOTO:
		return partial_declaration_type_goto;
	case KEYWORD_DO:
		return partial_declaration_type_do;
	case KEYWORD_WHILE:
		return partial_declaration_type_while;
	case KEYWORD_FOR:
		return partial_declaration_type_for;
	case KEYWORD_SWITCH:
		return partial_declaration_type_switch;
	case KEYWORD_ELSE:
		return partial_declaration_type_else;
	}

	// read ahead to identify the context
	int has_typedef = 0;
	while (1) {
		switch (token->token) {
		case KEYWORD_TYPEDEF:
			has_typedef = 1;
			break;

		case ASTERISK:
			partial_declaration->dereference_count++;
			break;

		case KEYWORD_REGISTER:
		case KEYWORD_EXTERN:
		case KEYWORD_STATIC:
		case KEYWORD_AUTO:
		case KEYWORD_CHAR:
		case KEYWORD_CONST:
		case KEYWORD_DOUBLE:
		case KEYWORD_ENUM:
		case KEYWORD_FLOAT:
		case KEYWORD_INT:
		case KEYWORD_LONG:
		case KEYWORD_SHORT:
		case KEYWORD_SIGNED:
		case KEYWORD_STRUCT:
		case KEYWORD_UNION:
		case KEYWORD_UNSIGNED:
		case KEYWORD_VOID:
		case KEYWORD_VOLATILE:
			// add to the type_name
			partial_declaration_concat(partial_declaration, token->text, NULL);

			// retain for fast decision on if a type
			if (token->token == KEYWORD_ENUM) partial_declaration->has_enum = 1;
			if (token->token == KEYWORD_STRUCT) partial_declaration->has_struct = 1;
			if (token->token == KEYWORD_UNION) partial_declaration->has_union = 1;

			break;

		case IDENTIFIER:
			// this could either be the variable name or type name

			// check for non-supported scenarios
			if (strcmp(token->text, "__try") == 0 || strcmp(token->text, "__except") == 0 || strcmp(token->text, "_asm") == 0) {
				printf("err: unsupported keyword '%s'\n", token->text);
				return partial_declaration_type_invalid;
			}

			// Add to both; later delimiter context decides which side was the real name.
			partial_declaration_concat(partial_declaration, token->text, token->text);
			break;

		case OPERATOR:
			// this is either ++ or --
			return partial_declaration_type_expression;

		case DEREFERENCE:
		case DOTREFERENCE:
			// this is an expression which is accessing a member of a struct/union

			// copy the operator
			strcpy_s(partial_declaration->operator, MAX_FULL_NAME_LENGTH, token->text);

			return partial_declaration_type_expression;

		case COLON:
			// this is a label (or in a struct initialization. eg. int a : 3;)
			// if label, then there is no spaces, same for variables
			partial_declaration_trim_type_name(partial_declaration);
			return partial_declaration_type_label;

		case LEFT_BRACKET:
		case ASSIGNMENT:
		case SEMICOLON:
		case COMMA:
			// this is a variable or expression
			partial_declaration_trim_type_name(partial_declaration);

			// if assignment, retain what type
			if (token->token == ASSIGNMENT) {
				strcpy_s(partial_declaration->operator, MAX_FULL_NAME_LENGTH,token->text);
			}

			// check if this is a variable declaration (eg. has a type) or an expression
			if (strlen(partial_declaration->type_name) > 0) {
				return partial_declaration_type_variable;
			}

			return partial_declaration_type_expression;

		case LEFT_CURLYBRACE:
			// this is a type
			partial_declaration_clear_variable_name(partial_declaration);

			// check that has_enum, has_struct, and has_union are mutually exclusive
			if (partial_declaration->has_enum + partial_declaration->has_struct + partial_declaration->has_union > 1 ||
				partial_declaration->has_enum + partial_declaration->has_struct + partial_declaration->has_union == 0) {
				printf("err: type has 0 or multiple types\n");
				return partial_declaration_type_invalid;
			}

			return partial_declaration_type_type;

		case LEFT_PARAM:
			// this may be the start of a function, function pointer, grouped declarator, or expression

			// check if this is an expression
			if (strlen(partial_declaration->variable_name) == 0 &&
				strlen(partial_declaration->type_name) == 0) {
				// eg. *(&a) = ...
				// eg. (*a) = ...
				return partial_declaration_type_expression;
			}

			// mark that this is a function (def or call)
			partial_declaration->is_function = 1;

			// read the next token
			token = tokenizer_next(token);

			// check if this is definitely a function
			if (strlen(partial_declaration->variable_name) > 0 &&
				strstr(partial_declaration->variable_name, " ") == NULL &&
				strcmp(partial_declaration->variable_name, partial_declaration->type_name) == 0 &&
				has_typedef == 0) {
				// this is a function call
				partial_declaration_clear_type_name(partial_declaration);
				return partial_declaration_type_expression;
			}

			switch (token->token) {
			case ASTERISK:
				// this is either a function pointer or a grouped variable declarator
			{
				// Grouped declarators share syntax with function pointers, so keep
				// enough suffix state to distinguish `(*p)[4]` from `(*fp)()`.
				int has_grouped_array = 0;
				int has_grouped_function = 0;
				do {
					partial_declaration->dereference_count++;
					// read next token
					token = tokenizer_next(token);
				} while (token->token == ASTERISK);

				while (token->token == KEYWORD_CONST ||
					token->token == KEYWORD_VOLATILE) {
					token = tokenizer_next(token);
					if (token == NULL) return partial_declaration_type_invalid;
				}

				if (token->token != IDENTIFIER) {
					printf("err: expected identifier\n");
					return partial_declaration_type_invalid;
				}
				// add to the variable name
				partial_declaration_concat(partial_declaration, NULL, token->text);
				// read next token
				token = tokenizer_next(token);

				// grouped declarators may contain array or parameter suffixes
				// such as (*fptr_arr[3])() or (*factory()).
				while (token->token == LEFT_BRACKET || token->token == LEFT_PARAM) {
					if (token->token == LEFT_BRACKET) {
						has_grouped_array = 1;
						int bracket_depth = 1;
						while (bracket_depth > 0) {
							token = tokenizer_next(token);
							if (token == NULL) {
								printf("err: expected ']'\n");
								return partial_declaration_type_invalid;
							}
							if (token->token == LEFT_BRACKET) bracket_depth++;
							else if (token->token == RIGHT_BRACKET) bracket_depth--;
						}
					}
					else {
						has_grouped_function = 1;
						int param_depth = 1;
						while (param_depth > 0) {
							token = tokenizer_next(token);
							if (token == NULL) {
								printf("err: expected ')'\n");
								return partial_declaration_type_invalid;
							}
							if (token->token == LEFT_PARAM) param_depth++;
							else if (token->token == RIGHT_PARAM) param_depth--;
						}
					}

					token = tokenizer_next(token);
					if (token == NULL) return partial_declaration_type_invalid;
				}

				if (token->token != RIGHT_PARAM) {
					printf("err: expected ')' found '%s'\n", token->text);
					return partial_declaration_type_invalid;
				}

				// read next token
				token = tokenizer_next(token);
				if (token == NULL) return partial_declaration_type_invalid;

				if (token->token == LEFT_PARAM) {
					int param_depth = 1;
					token = tokenizer_next(token);
					while (param_depth > 0) {
						if (token == NULL) {
							printf("err: expected ')'\n");
							return partial_declaration_type_invalid;
						}
						if (token->token == LEFT_PARAM) param_depth++;
						else if (token->token == RIGHT_PARAM) param_depth--;
						if (param_depth > 0) token = tokenizer_next(token);
					}

					token = tokenizer_next(token);
					if (token == NULL) return partial_declaration_type_invalid;

					if (has_grouped_function || has_typedef) {
						return partial_declaration_type_function_pointer;
					}

					if (has_grouped_array ||
						token->token == ASSIGNMENT ||
						token->token == SEMICOLON ||
						token->token == COMMA ||
						token->token == COLON ||
						token->token == RIGHT_PARAM) {
						return partial_declaration_type_variable;
					}

					if (token->token == LEFT_BRACKET ||
						token->token == LEFT_PARAM ||
						token->token == LEFT_CURLYBRACE) {
						return partial_declaration_type_function_pointer;
					}

					printf("err: expected '=' or ';' found '%s'\n", token->text);
					return partial_declaration_type_invalid;
				}
				if (has_grouped_function &&
					(token->token == LEFT_BRACKET ||
					 token->token == LEFT_PARAM ||
					 token->token == LEFT_CURLYBRACE ||
					 token->token == SEMICOLON)) {
					return partial_declaration_type_function_pointer;
				}
				if (token->token == LEFT_BRACKET ||
					token->token == ASSIGNMENT ||
					token->token == SEMICOLON ||
					token->token == COMMA ||
					token->token == COLON ||
					token->token == RIGHT_PARAM) {
					return partial_declaration_type_variable;
				}

				printf("err: expected '(' or '[' found '%s'\n", token->text);
				return partial_declaration_type_invalid;
			}
			default:
				// this is a function or function pointer
				partial_declaration_trim_type_name(partial_declaration);
				if (has_typedef) return partial_declaration_type_function_pointer;
				else return partial_declaration_type_function_or_pointer;
			}

			break;

		default:
			printf("err: SKIP '%s'\n", token->text);
			return partial_declaration_type_invalid;
		}

		// read next token
		token = tokenizer_next(token);
	}

	// invalid context
	return partial_declaration_type_invalid;
}
