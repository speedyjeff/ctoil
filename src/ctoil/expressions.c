#include "expressions.h"
#include "malloc_tracked.h"
#include "preprocessor.h"

#include <ctype.h>
#include <string.h>

#define printf tokenizer_printf

#define MAX_FULL_NAME_LENGTH 1024

// Expression parsing is intentionally recursive-descent with a small precedence
// rebalancer so token consumers can stop at caller-owned delimiters.

expression_def* read_expression_internal(tokenizer_token* token, int allow_top_level_comma);
expression_def* read_expression_lesser_precedence(tokenizer_token* token, int allow_top_level_comma);
expression_def* read_expression_operand(tokenizer_token* token, int allow_top_level_comma);
static expression_def* read_member_chain_expression(tokenizer_token* token, int allow_top_level_comma);
expression_def* read_designated_initializer_expression(tokenizer_token* token);
int expression_token_starts_declaration_like_include(tokenizer_token* token);
int skip_declaration_like_include(tokenizer_token* token);

static int expression_text_looks_numeric(const char* text) {
	size_t i = 0;

	if (text == NULL || text[0] == '\0') {
		return 0;
	}

	if (text[0] == '+' || text[0] == '-') {
		i = 1;
	}

	if (text[i] == '\0') {
		return 0;
	}

	for (; text[i] != '\0'; i++) {
		if (isalnum((unsigned char)text[i]) != 0 ||
			text[i] == '.' ||
			text[i] == '\'' ||
			text[i] == 'x' || text[i] == 'X' ||
			text[i] == 'b' || text[i] == 'B') {
			continue;
		}
		return 0;
	}

	return 1;
}

static void expression_apply_define_if_available(tokenizer_token* token, expression_def* exp) {
	preprocessor_context* preprocessor = NULL;

	if (token == NULL || exp == NULL || exp->operand == NULL || token->preprocessor_context == NULL) {
		return;
	}

	preprocessor = (preprocessor_context*)token->preprocessor_context;
	if (preprocessor->defines == NULL) {
		return;
	}

	for (int i = 0; i < preprocessor->defines->length; i++) {
		// Only simple object-like defines are folded here; function-like macros stay macros.
		variable_def* define = (variable_def*)list_get(preprocessor->defines, i);
		if (define == NULL ||
			define->kind != variable_kind_define ||
			define->name == NULL ||
			strcmp(define->name, exp->operand) != 0 ||
			define->initialization_expression == NULL ||
			define->initialization_expression->operand == NULL) {
			continue;
		}

		free(exp->operand);
		exp->operand = (char*)malloc(strlen(define->initialization_expression->operand) + 1);
		if (exp->operand == NULL) {
			return;
		}
		strcpy_s(exp->operand, strlen(define->initialization_expression->operand) + 1, define->initialization_expression->operand);

		if (exp->operand[0] == '"') {
			exp->kind = expression_kind_constant_string;
			// strip surrounding quotes to match tokenizer behavior
			size_t len = strlen(exp->operand);
			if (len >= 2 && exp->operand[len - 1] == '"') {
				size_t inner_len = len - 2;
				char* stripped = (char*)malloc(inner_len + 1);
				if (stripped != NULL) {
					strncpy_s(stripped, inner_len + 1, exp->operand + 1, inner_len);
					free(exp->operand);
					exp->operand = stripped;
				}
			}
		}
		else if (exp->operand[0] == '\'') {
			exp->kind = expression_kind_constant_character;
			// strip surrounding quotes to match tokenizer behavior
			size_t len = strlen(exp->operand);
			if (len >= 2 && exp->operand[len - 1] == '\'') {
				size_t inner_len = len - 2;
				char* stripped = (char*)malloc(inner_len + 1);
				if (stripped != NULL) {
					strncpy_s(stripped, inner_len + 1, exp->operand + 1, inner_len);
					free(exp->operand);
					exp->operand = stripped;
				}
			}
		}
		else if (expression_text_looks_numeric(exp->operand) != 0) {
			exp->kind = expression_kind_constant_number;
		}
		else {
			exp->kind = expression_kind_macro;
		}
		return;
	}
}

static int expression_operator_precedence(const char* op) {
	if (op == NULL) return 0;

	if (strcmp(op, ".") == 0 || strcmp(op, "->") == 0) return 140;
	if (strcmp(op, "*") == 0 || strcmp(op, "/") == 0 || strcmp(op, "%") == 0) return 130;
	if (strcmp(op, "+") == 0 || strcmp(op, "-") == 0) return 120;
	if (strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0) return 110;
	if (strcmp(op, "<") == 0 || strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 || strcmp(op, ">=") == 0) return 100;
	if (strcmp(op, "==") == 0 || strcmp(op, "!=") == 0) return 90;
	if (strcmp(op, "&") == 0) return 80;
	if (strcmp(op, "^") == 0) return 70;
	if (strcmp(op, "|") == 0) return 60;
	if (strcmp(op, "&&") == 0) return 50;
	if (strcmp(op, "||") == 0) return 40;
	if (strcmp(op, "?") == 0 || strcmp(op, ":") == 0) return 30;
	if (strcmp(op, "=") == 0 ||
		strcmp(op, "+=") == 0 ||
		strcmp(op, "-=") == 0 ||
		strcmp(op, "*=") == 0 ||
		strcmp(op, "/=") == 0 ||
		strcmp(op, "%=") == 0 ||
		strcmp(op, "&=") == 0 ||
		strcmp(op, "^=") == 0 ||
		strcmp(op, "|=") == 0 ||
		strcmp(op, ">>=") == 0 ||
		strcmp(op, "<<=") == 0) return 20;
	if (strcmp(op, ",") == 0) return 10;

	return 0;
}

static int expression_operator_is_left_associative(const char* op) {
	if (op == NULL) return 1;

	if (strcmp(op, "?") == 0 || strcmp(op, ":") == 0) return 0;
	if (strcmp(op, "=") == 0 ||
		strcmp(op, "+=") == 0 ||
		strcmp(op, "-=") == 0 ||
		strcmp(op, "*=") == 0 ||
		strcmp(op, "/=") == 0 ||
		strcmp(op, "%=") == 0 ||
		strcmp(op, "&=") == 0 ||
		strcmp(op, "^=") == 0 ||
		strcmp(op, "|=") == 0 ||
		strcmp(op, ">>=") == 0 ||
		strcmp(op, "<<=") == 0) {
		return 0;
	}

	return 1;
}

static expression_def* expression_rebalance_precedence(expression_def* exp) {
	expression_def* right = NULL;
	int current_precedence = 0;
	int right_precedence = 0;

	if (exp == NULL ||
		exp->kind != expression_kind_operator ||
		exp->operator == NULL ||
		exp->right == NULL ||
		exp->right->kind != expression_kind_operator ||
		exp->right->operator == NULL ||
		exp->right->is_grouped != 0) {
		return exp;
	}

	right = exp->right;
	current_precedence = expression_operator_precedence(exp->operator);
	right_precedence = expression_operator_precedence(right->operator);
	if (current_precedence == 0 || right_precedence == 0) {
		return exp;
	}

	if (right_precedence < current_precedence ||
		(right_precedence == current_precedence &&
		 expression_operator_is_left_associative(exp->operator) != 0)) {
		// Rotate A op1 (B op2 C) into (A op1 B) op2 C when C precedence requires it.
		exp->right = right->left;
		right->left = exp;
		return right;
	}

	return exp;
}

static expression_def* read_member_chain_expression(tokenizer_token* token, int allow_top_level_comma) {
	expression_def* exp = read_expression_operand(token, allow_top_level_comma);
	expression_def* tail = NULL;

	if (exp == NULL) {
		return NULL;
	}

	while (token->token == DOTREFERENCE ||
		token->token == DEREFERENCE ||
		token->token == LEFT_BRACKET) {
		// Member/index chains bind tighter than surrounding arithmetic.
		tail = exp;
		while (tail != NULL && tail->right != NULL) {
			tail = tail->right;
		}
		if (tail == NULL) {
			expression_def_destroy(exp);
			return NULL;
		}

		if (token->token == LEFT_BRACKET) {
			tail->array_details = read_expression_list(token);
			continue;
		}

		if (tail->operator != NULL) {
			printf("err: unexpected operator '%s'\n", tail->operator);
			expression_def_destroy(exp);
			return NULL;
		}

		tail->operator = (char*)malloc(strlen(token->text) + 1);
		if (tail->operator == NULL) {
			expression_def_destroy(exp);
			return NULL;
		}
		strcpy_s(tail->operator, strlen(token->text) + 1, token->text);

		token = tokenizer_next(token);
		if (token->token != IDENTIFIER) {
			printf("err: expected identifier found '%s'\n", token->text);
			expression_def_destroy(exp);
			return NULL;
		}

		tail->right = read_expression_operand(token, allow_top_level_comma);
		if (tail->right == NULL) {
			expression_def_destroy(exp);
			return NULL;
		}
	}

	return exp;
}

int expression_is_simple_cast_candidate(expression_def* exp) {
	if (exp == NULL) return 0;

	return exp->kind == expression_kind_variable &&
		exp->modifier == expression_operand_modifier_none &&
		exp->dereference_count == 0 &&
		exp->left == NULL &&
		exp->right == NULL &&
		exp->operator == NULL &&
		exp->function_parameters == NULL &&
		exp->array_details == NULL;
}

int expression_token_starts_cast_rhs(tokenizer_token* token) {
	if (token == NULL) return 0;

	switch (token->token) {
	case KEYWORD_SIZEOF:
	case STRING_CONSTANT:
	case CHAR_CONSTANT:
	case NUMBER_CONSTANT:
	case IDENTIFIER:
	case LEFT_PARAM:
	case ASTERISK:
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
		return 1;

	case OPERATOR:
		return strcmp(token->text, "&") == 0 ||
			strcmp(token->text, "!") == 0 ||
			strcmp(token->text, "~") == 0 ||
			strcmp(token->text, "++") == 0 ||
			strcmp(token->text, "--") == 0;
	}

	return 0;
}

int expression_is_typedef_like_candidate(expression_def* exp) {
	int has_upper = 0;
	int has_lower = 0;
	size_t operand_length = 0;

	if (expression_is_simple_cast_candidate(exp) == 0 ||
		exp->operand == NULL ||
		exp->operand[0] == '\0') {
		return 0;
	}

	operand_length = strlen(exp->operand);
	if (strcmp(exp->operand, "size_t") == 0 ||
		strcmp(exp->operand, "ptrdiff_t") == 0) {
		return 1;
	}

	if (operand_length > 2 &&
		exp->operand[operand_length - 2] == '_' &&
		exp->operand[operand_length - 1] == 't') {
		return 1;
	}

	for (size_t i = 0; i < operand_length; i++) {
		char c = exp->operand[i];
		if (c >= 'A' && c <= 'Z') {
			has_upper = 1;
		}
		else if (c >= 'a' && c <= 'z') {
			has_lower = 1;
		}
	}

	return has_upper != 0 && has_lower != 0;
}

int expression_token_starts_declaration_like_include(tokenizer_token* token) {
	if (token == NULL) return 0;

	switch (token->token) {
	case KEYWORD_TYPEDEF:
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
		return 1;
	}

	return 0;
}

int skip_declaration_like_include(tokenizer_token* token) {
	int paren_depth = 0;
	int bracket_depth = 0;
	int brace_depth = 0;

	if (token == NULL) return 0;

	while (token->token != INVALID && token->token != END_OF_FILE) {
		if (token->token == SEMICOLON &&
			paren_depth == 0 &&
			bracket_depth == 0 &&
			brace_depth == 0) {
			return 1;
		}

		switch (token->token) {
		case LEFT_PARAM:
			paren_depth++;
			break;
		case RIGHT_PARAM:
			if (paren_depth > 0) paren_depth--;
			break;
		case LEFT_BRACKET:
			bracket_depth++;
			break;
		case RIGHT_BRACKET:
			if (bracket_depth > 0) bracket_depth--;
			break;
		case LEFT_CURLYBRACE:
			brace_depth++;
			break;
		case RIGHT_CURLYBRACE:
			if (brace_depth > 0) brace_depth--;
			break;
		}

		token = tokenizer_next(token);
	}

	return token->token == END_OF_FILE;
}

int append_expression_list_tokens(list* exps, tokenizer_token* token, int is_initializer_list) {
	if (exps == NULL || token == NULL) return 0;

	if (token->token == START_OF_FILE) {
		token = tokenizer_next(token);
	}

	while (token->token != INVALID && token->token != END_OF_FILE) {
		if (token->token == COMMA) {
			token = tokenizer_next(token);
			continue;
		}

		if (token->token == PRE_PROCESSOR) {
			tokenizer_token* include_token = preprocessor_open_include(token);
			if (include_token != NULL) {
				if (append_expression_list_tokens(exps, include_token, is_initializer_list) != 1) {
					tokenizer_close(include_token);
					return 0;
				}
				tokenizer_close(include_token);
			}
			token = tokenizer_next(token);
			continue;
		}

		// Some includes are reused to declare struct members and to stand in for
		// initializer content. Those declaration tokens are not valid expressions,
		// so skip them rather than failing the whole initializer list.
		if (is_initializer_list != 0 &&
			expression_token_starts_declaration_like_include(token) != 0) {
			if (skip_declaration_like_include(token) != 1) {
				return 0;
			}
			if (token->token == SEMICOLON) {
				token = tokenizer_next(token);
			}
			continue;
		}

		expression_def* exp = NULL;
		if (is_initializer_list != 0 &&
			(token->token == DOTREFERENCE || token->token == LEFT_BRACKET)) {
			exp = read_designated_initializer_expression(token);
		}
		else {
			exp = read_expression(token);
		}

		if (exp == NULL) {
			printf("err: failed to read expression\n");
			return 0;
		}

		if (exp->kind == expression_kind_none) {
			expression_def_destroy(exp);
		}
		else if (list_add(exps, exp) != 0) {
			expression_def_destroy(exp);
			return 0;
		}
	}

	return 1;
}

expression_def* read_designated_initializer_expression(tokenizer_token* token) {
	if (token == NULL ||
		(token->token != DOTREFERENCE && token->token != LEFT_BRACKET)) {
		return NULL;
	}

	char designator[MAX_FULL_NAME_LENGTH] = { 0 };
	while (token->token != ASSIGNMENT) {
		if (token->token == INVALID ||
			token->token == END_OF_FILE ||
			token->token == COMMA ||
			token->token == RIGHT_CURLYBRACE) {
			printf("err: expected designated initializer assignment\n");
			return NULL;
		}

		if (strlen(designator) + strlen(token->text) + 1 >= MAX_FULL_NAME_LENGTH) {
			printf("err: designated initializer too long\n");
			return NULL;
		}
		strcat_s(designator, MAX_FULL_NAME_LENGTH, token->text);
		token = tokenizer_next(token);
	}

	expression_def* exp = expression_def_create();
	if (exp == NULL) return NULL;
	exp->kind = expression_kind_operator;

	exp->operand = (char*)malloc(strlen(designator) + 1);
	if (exp->operand == NULL) {
		expression_def_destroy(exp);
		return NULL;
	}
	strcpy_s(exp->operand, strlen(designator) + 1, designator);

	exp->operator = (char*)malloc(2);
	if (exp->operator == NULL) {
		expression_def_destroy(exp);
		return NULL;
	}
	strcpy_s(exp->operator, 2, "=");

	token = tokenizer_next(token);
	exp->right = read_expression(token);
	if (exp->right == NULL) {
		printf("err: failed to read designated initializer\n");
		expression_def_destroy(exp);
		return NULL;
	}

	return exp;
}

//
// parse
//

list* read_expression_list(tokenizer_token* token) {
	// return a list of expressions
	// case '{': array initializer
	//  eg. int a[] = {0,1,1,34,6+4+3};
	//         returns ["0", "1", "1", "34", "6+4+3" as expression]
	// case '(': function call
	//  eg. foo(1,2,3)
	//         returns ["1", "2", "3"]
	// case '[': array index
	//  eg. a[1][2]
	//         returns ["1", "2"]
	list* exps = list_create(2);
	int is_initializer_list = 0;

	if (token->token == LEFT_BRACKET) {
		// gather all the indices
		while (token->token == LEFT_BRACKET) {
			// read next token
			token = tokenizer_next(token);

			// get the array index (expression)
			expression_def* array_size = read_expression(token);

			// add it to the list
			if (list_add(exps, array_size) != 0) {
				expression_def_destroy(array_size);
				for(int i=0; i<exps->length; i++) expression_def_destroy((expression_def*)list_get(exps, i));
				list_destroy(exps);
				return NULL;
			}

			// ensure at the end of the array declaration
			if (token->token != RIGHT_BRACKET) {
				printf("err: expected ']'\n");
				// release
				for(int i=0; i<exps->length; i++) expression_def_destroy((expression_def*)list_get(exps, i));
				list_destroy(exps);
				return NULL;
			}
			token = tokenizer_next(token);
		}

		return exps;
	}

	// check that this is either a '{' or '('
	if (token->token == LEFT_CURLYBRACE) {
		is_initializer_list = 1;
		// read next token
		token = tokenizer_next(token);
	}

	// parse each expression until reaching '}' or ')'
	while (1) {
		// check token
		if (token->token == COMMA) {
			// get next token
			token = tokenizer_next(token);
		}
		if (token->token == RIGHT_CURLYBRACE ||
			token->token == RIGHT_PARAM) {
			// get next token
			token = tokenizer_next(token);
			
			return exps;
		}
		if (token->token == PRE_PROCESSOR) {
			tokenizer_token* include_token = preprocessor_open_include(token);
			if (include_token != NULL) {
				if (append_expression_list_tokens(exps, include_token, is_initializer_list) != 1) {
					for (int i = 0; i < exps->length; i++) expression_def_destroy((expression_def*)list_get(exps, i));
					list_destroy(exps);
					tokenizer_close(include_token);
					return NULL;
				}
				tokenizer_close(include_token);
			}

			token = tokenizer_next(token);
			continue;
		}

		// get the inner expression
		expression_def* exp = NULL;
		if (is_initializer_list != 0 &&
			(token->token == DOTREFERENCE || token->token == LEFT_BRACKET)) {
			exp = read_designated_initializer_expression(token);
		}
		else {
			exp = read_expression(token);
		}

		if (exp == NULL) {
			printf("err: failed to read expression\n");
			for (int i = 0; i < exps->length; i++) expression_def_destroy((expression_def*)list_get(exps, i));
			list_destroy(exps);
			return NULL;
		}

		// add to the list
		if (exp->kind == expression_kind_none) {
			// this is an empty expression
			expression_def_destroy(exp);
		}
		else {
			if (list_add(exps, exp) != 0) {
				expression_def_destroy(exp);
				for (int i = 0; i < exps->length; i++) {
					expression_def_destroy((expression_def*)list_get(exps, i));
				}
				list_destroy(exps);
				return NULL;
			}
		}
	}
}

// read in the operand (including modifiers, type casting, dereferencing, etc.)
expression_def* read_expression_operand(tokenizer_token* token, int allow_top_level_comma) {
	// read the operand

	expression_def* exp = NULL;
	expression_operand_modifier mod = expression_operand_modifier_none;
	int dereference_count = 0;
	int is_negative = 0;
	char cast_type[MAX_FULL_NAME_LENGTH];
	cast_type[0] = '\0';

	// todo - there is a possible problem with repeated operators and ordering with the approach below

	// check and apply pre-modifiers
	while (token->token == OPERATOR || token->token == ASTERISK) {
		if (token->token == OPERATOR) {
			if (strcmp(token->text, "-") == 0) {
				is_negative = 1;
			}
			else if (strcmp(token->text, "+") == 0) {
				// todo what does this mean?
			}
			else if (strcmp(token->text, "~") == 0) {
				mod |= expression_operand_modifier_bitwise_not;
			}
			else if (strcmp(token->text, "!") == 0) {
				mod |= expression_operand_modifier_not;
			}
			else if (strcmp(token->text, "!!") == 0) {
				mod |= expression_operand_modifier_boolean_cast;
			}
			else if (strcmp(token->text, "++") == 0) {
				mod |= expression_operand_modifier_pre_increment;
			}
			else if (strcmp(token->text, "--") == 0) {
				mod |= expression_operand_modifier_pre_decrement;
			}
			else if (strcmp(token->text, "&") == 0) {
				mod |= expression_operand_modifier_addressof;
			}
			else {
				// read_expression was asked to parse a part of an expression (eg. a[9] == 0).  this will see the '==' and return NULL
				return NULL;
			}
		}

		if (token->token == ASTERISK) {
			mod |= expression_operand_modifier_dereference;
			dereference_count++;
		}

		// read next token
		token = tokenizer_next(token);
	}

	// read the operand
	expression_def* new_exp = NULL;
	switch (token->token) {
	case KEYWORD_SIZEOF:
	case STRING_CONSTANT:
	case CHAR_CONSTANT:
	case NUMBER_CONSTANT:
	case IDENTIFIER:
		// read the operand
		exp = expression_def_create();
		exp->modifier |= mod;
		exp->dereference_count = dereference_count;
		exp->operand = (char*)malloc(strlen(token->text) + 2);
		if (exp->operand == NULL) return NULL;
		if (is_negative == 1) {
			if (token->token == NUMBER_CONSTANT) {
				// add the negate directly on the constant
				strcpy_s(exp->operand, strlen(token->text) + 2, "-");
				strcat_s(exp->operand, strlen(token->text) + 2, token->text);
			}
			else {
				// add the negate modifer
				exp->modifier |= expression_operand_modifier_negate;
				strcpy_s(exp->operand, strlen(token->text) + 2, token->text);
			}
		}
		else {
			strcpy_s(exp->operand, strlen(token->text) + 2, token->text);
		}

		// set type
		if (token->token == STRING_CONSTANT) exp->kind = expression_kind_constant_string;
		else if (token->token == CHAR_CONSTANT) exp->kind = expression_kind_constant_character;
		else if (token->token == NUMBER_CONSTANT) exp->kind = expression_kind_constant_number;
		else exp->kind = expression_kind_variable;

		if (token->token == IDENTIFIER) {
			expression_apply_define_if_available(token, exp);
		}

		// read next token
		token = tokenizer_next(token);

		// array
		if (token->token == LEFT_BRACKET) {
			// set as an array
			exp->array_details = read_expression_list(token);
		}

		// check for post increment or decrement
		if (token->token == OPERATOR) {
			if (strcmp(token->text, "++") == 0) {
				exp->modifier |= expression_operand_modifier_post_increment;
				// read next token
				token = tokenizer_next(token);
			}
			else if (strcmp(token->text, "--") == 0) {
				exp->modifier |= expression_operand_modifier_post_decrement;
				// read next token
				token = tokenizer_next(token);
			}
		}

		// check if this is a '(' which indicates that this is a method
		if (token->token == LEFT_PARAM) {
			exp->kind = expression_kind_function;

			// read the parameters and put in the the linked list (empty parameter list is a NULL)
			token = tokenizer_next(token);
			exp->function_parameters = read_expression_list(token);
		}

		return exp;

	case LEFT_PARAM:
		// this is an parenthesis separated expression or cast
		if (mod != expression_operand_modifier_none && 
			(mod & expression_operand_modifier_dereference) == 0 &&
			(mod & expression_operand_modifier_bitwise_not) == 0 &&
			(mod & expression_operand_modifier_not) == 0 &&
			(mod & expression_operand_modifier_boolean_cast) == 0 &&
			(mod & expression_operand_modifier_addressof) == 0) {
			printf("err: unexpected modifier\n");
			return NULL;
		}

		// read next token
		token = tokenizer_next(token);

		// check if this is empty (eg. ())
		if (token->token == RIGHT_PARAM) {
			exp = expression_def_create();
			return exp;
		}

		// read the rest of the expression
		// NOTE: this must bump back to the top level read expression (as it needs to resolve boolean operators)
		exp = read_expression_internal(token, 1 /* allow comma operator inside (...) */);
		if (exp == NULL) {
			printf("err: failed to read expression\n");
			return NULL;
		}

		// Mark the expression as grouped (parenthesized) so precedence
		// rebalancing does not rotate through it.
		exp->is_grouped = 1;
		
		if (token->token != RIGHT_PARAM) {
			printf("err: expected operand modifier\n");
			expression_def_destroy(exp);
			return NULL;
		}

		// read past the ')'
		token = tokenizer_next(token);

		// Typedef-style casts such as `(size_t)value` or compound literals such as
		// `(Point){1, 2}` arrive here as a grouped identifier. When the grouped
		// identifier is immediately followed by another operand or an initializer
		// list, reinterpret it as a cast target instead of a grouped variable.
		if (token->token == LEFT_CURLYBRACE &&
			exp->right == NULL &&
			(exp->kind == expression_kind_cast ||
				expression_is_typedef_like_candidate(exp) != 0)) {
			exp->kind = expression_kind_cast;
			exp->right = read_expression_internal(token, allow_top_level_comma);
			if (exp->right == NULL) {
				printf("err: failed to read compound literal initializer\n");
				expression_def_destroy(exp);
				return NULL;
			}
		}
		else if (expression_is_simple_cast_candidate(exp) != 0 &&
			expression_token_starts_cast_rhs(token) != 0) {
			exp->kind = expression_kind_cast;
		}

		// Read the cast operand.  Both typedef-style casts like (size_t)*ptr
		// and keyword casts like (unsigned char)*text arrive here with
		// exp->right == NULL.  Without this, the operand token (e.g. '*') is
		// left for the binary-operator layer which misparses it.
		if (exp->kind == expression_kind_cast && exp->right == NULL &&
			expression_token_starts_cast_rhs(token) != 0) {
			exp->right = read_member_chain_expression(token, allow_top_level_comma);
			if (exp->right == NULL) {
				expression_def_destroy(exp);
				return NULL;
			}
		}

		// Apply outer modifiers after resolving whether the grouped expression is a
		// plain grouping, a cast, or a compound literal.
		if (mod != expression_operand_modifier_none) {
			expression_def* new_exp = expression_def_create();
			if (new_exp == NULL) {
				expression_def_destroy(exp);
				return NULL;
			}
			new_exp->kind = expression_kind_compound_expression;
			new_exp->modifier |= mod;
			new_exp->dereference_count = dereference_count;
			new_exp->right = exp;
			exp = new_exp;
		}

		// grouped expressions can still be immediately followed by postfix
		// operators such as a function call, array index, or post ++/--.
		while (1) {
			if (token->token == LEFT_BRACKET) {
				exp->array_details = read_expression_list(token);
				continue;
			}

			if (token->token == DOTREFERENCE || token->token == DEREFERENCE) {
				expression_def* member_exp = expression_def_create();
				if (member_exp == NULL) {
					expression_def_destroy(exp);
					return NULL;
				}
				member_exp->kind = expression_kind_operator;
				member_exp->left = exp;
				member_exp->operator = (char*)malloc(strlen(token->text) + 1);
				if (member_exp->operator == NULL) {
					expression_def_destroy(member_exp);
					expression_def_destroy(exp);
					return NULL;
				}
				strcpy_s(member_exp->operator, strlen(token->text) + 1, token->text);

				token = tokenizer_next(token);
				if (token->token != IDENTIFIER) {
					printf("err: expected identifier found '%s'\n", token->text);
					expression_def_destroy(member_exp);
					return NULL;
				}

				member_exp->right = read_member_chain_expression(token, allow_top_level_comma);
				if (member_exp->right == NULL) {
					expression_def_destroy(member_exp);
					return NULL;
				}

				exp = member_exp;
				continue;
			}

			if (token->token == LEFT_PARAM &&
				exp->kind != expression_kind_cast) {
				exp->function_parameters = read_expression_list(token);
				if (exp->kind == expression_kind_variable) {
					exp->kind = expression_kind_function;
				}
				continue;
			}

			if (token->token == OPERATOR) {
				if (strcmp(token->text, "++") == 0) {
					exp->modifier |= expression_operand_modifier_post_increment;
					token = tokenizer_next(token);
					continue;
				}
				else if (strcmp(token->text, "--") == 0) {
					exp->modifier |= expression_operand_modifier_post_decrement;
					token = tokenizer_next(token);
					continue;
				}
			}

			break;
		}

		return exp;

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
		if (mod != expression_operand_modifier_none) {
			printf("err: expected operand modifier\n");
			expression_def_destroy(exp);
			return NULL;
		}

		// this is a cast
		exp = expression_def_create();
		exp->kind = expression_kind_cast;

		// read additional parts of the cast until the matching ')'. This needs to
		// keep nested () and [] intact so forms like `void (*)(void)` round-trip.
		int param_depth = 0;
		int bracket_depth = 0;
		while (token->token != INVALID && token->token != END_OF_FILE) {
			if (token->token == RIGHT_PARAM &&
				param_depth == 0 &&
				bracket_depth == 0) {
				break;
			}

			if (cast_type[0] != '\0') {
				strcat_s(cast_type, MAX_FULL_NAME_LENGTH, " ");
			}
			if (strlen(cast_type) + strlen(token->text) + 1 > MAX_FULL_NAME_LENGTH) {
				printf("err: cast type too long\n");
				expression_def_destroy(exp);
				return NULL;
			}
			strcat_s(cast_type, MAX_FULL_NAME_LENGTH, token->text);

			if (token->token == LEFT_PARAM) param_depth++;
			else if (token->token == RIGHT_PARAM && param_depth > 0) param_depth--;
			else if (token->token == LEFT_BRACKET) bracket_depth++;
			else if (token->token == RIGHT_BRACKET && bracket_depth > 0) bracket_depth--;

			// advance
			token = tokenizer_next(token);
		}

		if (token->token != RIGHT_PARAM) {
			printf("err: expected ')' to end cast\n");
			expression_def_destroy(exp);
			return NULL;
		}

		// transfer into expression
		if (exp->operand != NULL) {
			printf("err: unexpected operand\n");
			expression_def_destroy(exp);
			return NULL;
		}
		exp->operand = (char*)malloc(strlen(cast_type) + 1);
		if (exp->operand == NULL) return NULL;
		strcpy_s(exp->operand, strlen(cast_type) + 1, cast_type);

		return exp;

	case SEMICOLON:
	case COMMA:
		// end of expression (exp is NULL here)
		return NULL;

	case ASSIGNMENT:
		// pass through (exp is NULL here)
		return NULL;

	default:
		printf("err: unexpected token '%s'\n", token->text);
		return NULL;
	}
}

expression_def* read_expression_with_precedence(tokenizer_token* token, int allow_top_level_comma) {
	expression_def* exp = read_expression_operand(token, allow_top_level_comma);

	int dereference_count = 0;
	switch (token->token) {
	case ASSIGNMENT:
	case ASTERISK:
	case OPERATOR:
		// check that this is a lesser operator '+' or '-' (or other)
		if (
			// precedence arithmetic operators
			strcmp(token->text, "*") != 0 &&
			strcmp(token->text, "/") != 0 &&
			strcmp(token->text, "%") != 0 &&
			strcmp(token->text, "&") != 0 &&
			strcmp(token->text, "^") != 0 &&
			strcmp(token->text, "<<") != 0 &&
			strcmp(token->text, ">>") != 0 &&
			// assignment
			strcmp(token->text, "=") != 0 &&
			strcmp(token->text, "*=") != 0 &&
			strcmp(token->text, "/=") != 0 &&
			strcmp(token->text, "%=") != 0 &&
			strcmp(token->text, "&=") != 0 &&
			strcmp(token->text, "^=") != 0 &&
			strcmp(token->text, ">>=") != 0 &&
			strcmp(token->text, "<<=") != 0 &&
			// boolean
			strcmp(token->text, "==") != 0 &&
			strcmp(token->text, "!=") != 0 &&
			strcmp(token->text, ">=") != 0 &&
			strcmp(token->text, "<=") != 0 &&
			strcmp(token->text, ">") != 0 &&
			strcmp(token->text, "<") != 0) {
			// less precedence operator
			return exp;
		}

		// create a new expression node
		expression_def* new_exp = expression_def_create();
		if (new_exp == NULL) {
			expression_def_destroy(exp);
			return NULL;
		}
		new_exp->kind = expression_kind_operator;

		// this is an operator
		new_exp->operator = (char*)malloc(strlen(token->text) + 1);
		if (new_exp->operator == NULL) {
			expression_def_destroy(new_exp);
			expression_def_destroy(exp);
			return NULL;
		}
		strcpy_s(new_exp->operator, strlen(token->text) + 1, token->text);

		// read the next operand
		token = tokenizer_next(token);

		// count the number of asterisks
		if (strcmp(new_exp->operator, "*") == 0) {
			while (token->token == ASTERISK) {
				dereference_count++;
				// read next token
				token = tokenizer_next(token);
			}
		}

		// check if the operator was an asterisk and the next token is a right param (eg. cast)
		if (strcmp(new_exp->operator, "*") == 0 && token->token == RIGHT_PARAM) {
			// this is actually a cast
			exp->kind = expression_kind_cast;
			// todo check if this exceeds the dereference limit
			exp->modifier |= expression_operand_modifier_cast_dereference;
			exp->cast_dereference_count = dereference_count + 1;

			// delete the just created new expression
			expression_def_destroy(new_exp);

			// return this as a cast
			return exp;
		}

		// Parse the RHS without letting the comma operator escape this operand.
		// Top-level comma chaining is handled by the enclosing parser level so
		// assignment/arithmetic precedence matches C.
		new_exp->right = read_expression_lesser_precedence(token, 0);
		new_exp->left = exp;
		exp = expression_rebalance_precedence(new_exp);

		// if there is a dereference, need to apply it to the right side
		if (dereference_count > 0) {
			if (exp->right == NULL) {
				printf("err: expected expression\n");
				expression_def_destroy(exp);
				return NULL;
			}
			exp->right->modifier |= expression_operand_modifier_dereference;
			if (exp->right->dereference_count > 0) {
				printf("err: unexpected dereference\n");
				expression_def_destroy(exp);
				return NULL;
			}
			exp->right->dereference_count = dereference_count;
		}

		return exp;

	default:
		return exp;
	}
}

// read an expression as the lesser precedence expression
expression_def* read_expression_lesser_precedence(tokenizer_token* token, int allow_top_level_comma) {
	// read an expression
	// eg. a + b < c
	expression_def* exp = read_expression_with_precedence(token, allow_top_level_comma);

	// read the lesser expression
	expression_def* new_exp = NULL;
continue_expression:
	switch (token->token) {
	case ASSIGNMENT:
	case ASTERISK:
	case OPERATOR:
		// check that this is a lesser operator '+' or '-' (or other)
		if (strcmp(token->text, "?") == 0) {
			// ternary has lower precedence than && and ||, so return
			// and let read_expression_internal handle it at the top level.
			return exp;
		}
		else if (strcmp(token->text, "++") == 0 || strcmp(token->text, "--") == 0) {
			// eg. (*a)++;
			if (strcmp(token->text, "++") == 0) exp->modifier |= expression_operand_modifier_post_increment;
			else exp->modifier |= expression_operand_modifier_post_decrement;
			// read next token
			token = tokenizer_next(token);
			// allow the expression to continue in comma operators, for-loop
			// increments, array indexes, and grouped expressions.
			if (token->token != SEMICOLON &&
				token->token != COMMA &&
				token->token != RIGHT_PARAM &&
				token->token != RIGHT_BRACKET &&
				token->token != RIGHT_CURLYBRACE &&
				token->token != COLON) {
				printf("err: expected ';'\n");
				expression_def_destroy(exp);
				return NULL;
			}
			return exp;
		}
		else if (strcmp(token->text, "&&") == 0 || strcmp(token->text, "||") == 0) {
			// return back to the top level and handle this as a boolean expression
			return exp;
		}

		// create a new expression node
		new_exp = expression_def_create();
		if (new_exp == NULL) {
			expression_def_destroy(exp);
			return NULL;
		}
		new_exp->kind = expression_kind_operator;

		// this is an operator
		new_exp->operator = (char*)malloc(strlen(token->text) + 1);
		if (new_exp->operator == NULL) {
			expression_def_destroy(new_exp);
			expression_def_destroy(exp);
			return NULL;
		}
		strcpy_s(new_exp->operator, strlen(token->text) + 1, token->text);

		// read the next operand
		token = tokenizer_next(token);
		new_exp->right = read_expression_lesser_precedence(token, 0);
		new_exp->left = exp;
		exp = expression_rebalance_precedence(new_exp);

		return exp;

	case COMMA:
		if (allow_top_level_comma == 0) {
			return exp;
		}

		while (token->token == COMMA) {
			new_exp = expression_def_create();
			if (new_exp == NULL) {
				expression_def_destroy(exp);
				return NULL;
			}
			new_exp->kind = expression_kind_operator;
			new_exp->operator = (char*)malloc(2);
			if (new_exp->operator == NULL) {
				expression_def_destroy(new_exp);
				expression_def_destroy(exp);
				return NULL;
			}
			strcpy_s(new_exp->operator, 2, ",");

			token = tokenizer_next(token);
			new_exp->right = read_expression_lesser_precedence(token, 0);
			if (new_exp->right == NULL) {
				expression_def_destroy(new_exp);
				expression_def_destroy(exp);
				return NULL;
			}
			new_exp->left = exp;
			exp = new_exp;
		}
		return exp;

	case DOTREFERENCE:
	case DEREFERENCE:
		// identify the right place to put the array access
		new_exp = exp;
		while (new_exp != NULL && new_exp->right != NULL) {
			new_exp = new_exp->right;
		}
		if (new_exp == NULL) {
			printf("err: failed to find end of expression\n");
			expression_def_destroy(exp);
			return NULL;
		}

		// add this operator to the current expression
		if (new_exp->operator != NULL) {
			printf("err: unexpected operator '%s'\n", new_exp->operator);
			expression_def_destroy(exp);
			return NULL;
		}
		new_exp->operator = (char*)malloc(strlen(token->text) + 1);
		if (new_exp->operator == NULL) return NULL;
		strcpy_s(new_exp->operator, strlen(token->text) + 1, token->text);

		// get the next token
		token = tokenizer_next(token);

		if (token->token != IDENTIFIER) {
			printf("err: expected identifier found '%s'\n", token->text);
			expression_def_destroy(exp);
			return NULL;
		}

		// Member access binds to the immediate identifier/postfix chain on the
		// right-hand side; broader arithmetic should be parsed by the outer
		// expression logic instead of being swallowed into `p.(x * 2)`.
		new_exp->right = read_member_chain_expression(token, allow_top_level_comma);
		if (new_exp->right == NULL) {
			expression_def_destroy(exp);
			return NULL;
		}

		goto continue_expression;

	case LEFT_BRACKET:
		// identify the right place to put the array access
		new_exp = exp;
		while (new_exp != NULL && new_exp->right != NULL) {
			new_exp = new_exp->right;
		}
		if (new_exp == NULL) {
			printf("err: failed to find end of expression\n");
			expression_def_destroy(exp);
			return NULL;
		}

		// this is an array
		new_exp->array_details = read_expression_list(token);

		goto continue_expression;

	case RIGHT_CURLYBRACE:
	case LEFT_CURLYBRACE:
	case SEMICOLON:
	case RIGHT_PARAM:
	case COLON:
	case RIGHT_BRACKET:
	case END_OF_FILE:
		return exp;

	case KEYWORD_SIZEOF:
	case STRING_CONSTANT:
	case CHAR_CONSTANT:
	case NUMBER_CONSTANT:
	case IDENTIFIER:
	case KEYWORD_VOLATILE:
	case LEFT_PARAM:
		// in cases of a cast (int)a, the expression 'extends' beyond what would be expected
		// identify the right place to put the array access
		new_exp = exp;
		while (new_exp != NULL && new_exp->right != NULL) {
			new_exp = new_exp->right;
		}
		if (new_exp == NULL) {
			printf("err: failed to find end of expression\n");
			expression_def_destroy(exp);
			return NULL;
		}
		new_exp->right = read_expression_lesser_precedence(token, allow_top_level_comma);
		return exp;

	default:
		printf("err: unexpected token '%s'\n", token->text);
		expression_def_destroy(exp);
		return NULL;
	}
}

expression_def* read_expression_internal(tokenizer_token* token, int allow_top_level_comma) {
	// read an expression
	// eg. a + b < c

	if (token->token == LEFT_CURLYBRACE) {
		// this is a list of expressions for this array initialization
		expression_def* array_init = expression_def_create();
		if (array_init == NULL) {
			return NULL;
		}
		array_init->kind = expression_kind_array_initialization;
		array_init->array_details = read_expression_list(token);

		if (array_init->array_details == NULL) {
			expression_def_destroy(array_init);
			return NULL;
		}

		return array_init;
	}

	// read the expression
	expression_def* exp = read_expression_lesser_precedence(token, allow_top_level_comma);
	expression_def* head = exp;

	// check if boolean expression
	expression_def* new_exp = NULL;
	while ((token->token == OPERATOR || token->token == ASTERISK) &&
		   (strcmp(token->text, "&&") == 0 || strcmp(token->text, "||") == 0)) {
		new_exp = expression_def_create();
		if (new_exp == NULL) {
			expression_def_destroy(head);
			return NULL;
		}
		new_exp->kind = expression_kind_operator;

		// this is an operator
		new_exp->operator = (char*)malloc(strlen(token->text) + 1);
		if (new_exp->operator == NULL) {
			expression_def_destroy(new_exp);
			expression_def_destroy(head);
			return NULL;
		}
		strcpy_s(new_exp->operator, strlen(token->text) + 1, token->text);

		// read the next operand
		token = tokenizer_next(token);
		new_exp->right = read_expression_lesser_precedence(token, 0);

		// if this is an &&, then it has higher precedence
		if (strcmp(new_exp->operator, "&&") == 0 &&
			exp->operator != NULL &&
			exp->is_grouped == 0 &&
			(strcmp(exp->operator, "||") == 0 || strcmp(exp->operator, "&&") == 0)) {
			// fit new_exp into existing expression tree (ONLY if this is not the first boolean operator)
			
			// move the exp->right to new_exp->left
			new_exp->left = exp->right;
			// move new_exp to exp->right
			exp->right = new_exp;
		}
		else {
			// new_exp becomes the top
			new_exp->left = head;
			head = new_exp;
		}
		exp = new_exp;
	}

	// ternary (?:) has the lowest operator precedence (below && and ||),
	// so handle it here after the boolean expression loop.
	if ((token->token == OPERATOR || token->token == ASTERISK) &&
		strcmp(token->text, "?") == 0) {
		if (head->kind == expression_kind_none) {
			printf("err: unexpected conditional expression\n");
			expression_def_destroy(head);
			return NULL;
		}

		expression_def* q_exp = expression_def_create();
		if (q_exp == NULL) {
			expression_def_destroy(head);
			return NULL;
		}
		q_exp->kind = expression_kind_operator;
		q_exp->operator = (char*)malloc(2);
		if (q_exp->operator == NULL) {
			expression_def_destroy(q_exp);
			expression_def_destroy(head);
			return NULL;
		}
		strcpy_s(q_exp->operator, 2, "?");

		expression_def* c_exp = expression_def_create();
		if (c_exp == NULL) {
			expression_def_destroy(q_exp);
			expression_def_destroy(head);
			return NULL;
		}
		c_exp->kind = expression_kind_operator;
		c_exp->operator = (char*)malloc(2);
		if (c_exp->operator == NULL) {
			expression_def_destroy(c_exp);
			expression_def_destroy(q_exp);
			expression_def_destroy(head);
			return NULL;
		}
		strcpy_s(c_exp->operator, 2, ":");

		q_exp->left = head;
		q_exp->right = c_exp;

		token = tokenizer_next(token);
		c_exp->left = read_expression_lesser_precedence(token, allow_top_level_comma);

		if (token->token != COLON) {
			printf("err: expected ':' found '%s'\n", token->text);
			expression_def_destroy(q_exp);
			return NULL;
		}
		token = tokenizer_next(token);

		c_exp->right = read_expression_lesser_precedence(token, allow_top_level_comma);

		head = q_exp;
		exp = q_exp;
	}

	if (allow_top_level_comma != 0) {
		while (token->token == COMMA) {
			new_exp = expression_def_create();
			if (new_exp == NULL) {
				expression_def_destroy(head);
				return NULL;
			}
			new_exp->kind = expression_kind_operator;
			new_exp->operator = (char*)malloc(2);
			if (new_exp->operator == NULL) {
				expression_def_destroy(new_exp);
				expression_def_destroy(head);
				return NULL;
			}
			strcpy_s(new_exp->operator, 2, ",");

			token = tokenizer_next(token);
			new_exp->left = head;
			new_exp->right = read_expression_lesser_precedence(token, 0);
			if (new_exp->right == NULL) {
				expression_def_destroy(new_exp);
				expression_def_destroy(head);
				return NULL;
			}

			head = new_exp;
			exp = new_exp;
		}
	}

	// check that we are at the end of this expression
	if (token->token != SEMICOLON &&        // end of line
		token->token != COMMA &&            // parameter list
		token->token != RIGHT_PARAM &&      // (expression)
		token->token != RIGHT_BRACKET &&    // arrays
		token->token != RIGHT_CURLYBRACE && // array initialization
		token->token != LEFT_CURLYBRACE &&  // start of the next block
		token->token != COLON &&            // switch case
		token->token != END_OF_FILE         // end of an included token stream
		) {
		printf("err: expected ';' or ',' or ')' or ']' or '}' or EOF found '%s'\n", token->text);
		expression_def_destroy(head);
		return NULL;
	}

	return head;
}

expression_def* read_expression(tokenizer_token* token) {
	return read_expression_internal(token, 0 /* top-level commas terminate lists */);
}

expression_def* read_expression_allow_comma(tokenizer_token* token) {
	return read_expression_internal(token, 1 /* allow comma operator for full expressions */);
}
