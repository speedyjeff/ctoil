#include "partial_declaration.h"
#include "expressions.h"
#include "semanticizer.h"
#include "tokens.h"
#include "preprocessor.h"

#include <stdlib.h>
#include <string.h>
#include "malloc_tracked.h"

#define printf tokenizer_printf

// todo set precondition tokens for each of the parse functions

// The semanticizer consumes tokenizer output and builds the project AST. It is
// tolerant enough to parse ctoil's C subset while preserving source structure
// needed by both C and IL emitters.

int read_balanced_tokens(tokenizer_token* token, tokens open_token, tokens close_token);
int read_single_type_variable_list(variable_collection* members, tokenizer_token* token);
static void import_include_defines(tokenizer_token* target_token, tokenizer_token* include_token);

//
// helper functions
//
// todo - should all CONSTANT_NUMBER be converted from their 'natural' form into a normalized (eg. 0B11 to 3)
long long string_to_numeric(char* text) {
	// Handle decimal, hex, octal, and binary while tolerating C digit separators.
	char normalized[128] = { 0 };
	char* numeric_text = normalized;
	size_t out_index = 0;
	int is_negative = 0;

	if (text == NULL || strlen(text) <= 0) return 0;

	for (size_t i = 0; text[i] != '\0' && out_index + 1 < sizeof(normalized); i++) {
		if (text[i] == '\'') {
			continue;
		}
		normalized[out_index++] = text[i];
	}
	normalized[out_index] = '\0';

	if (numeric_text[0] == '-') {
		is_negative = 1;
		numeric_text++;
	}
	else if (numeric_text[0] == '+') {
		numeric_text++;
	}

	if (strlen(numeric_text) >= 2 && numeric_text[0] == '0' &&
		(numeric_text[1] == 'b' || numeric_text[1] == 'B')) {
		long long value = strtoll(numeric_text + 2, NULL, 2);
		return is_negative != 0 ? -value : value;
	}

	return strtoll(normalized, NULL, 0);
}

int char_to_numeric(const char* char_literal) {
    if (char_literal == NULL || strlen(char_literal) == 0) return 0;
    
    // Handle single character without quotes
    if (strlen(char_literal) == 1) {
        return char_literal[0];
    }
    
    // Remove surrounding quotes if present
    const char* content = char_literal;
    int start_offset = 0;
    int end_offset = 0;
    
    if (char_literal[0] == '\'') {
        start_offset = 1;
        end_offset = 1;
    }
    
    content = char_literal + start_offset;
    int len = (int)strlen(char_literal) - start_offset - end_offset;
    
    if (len <= 0) return 0;
    
    // Handle escape sequences
    if (content[0] == '\\' && len > 1) {
        switch (content[1]) {
            case '0': return 0;     // \0
            case 'n': return 10;    // \n
            case 'r': return 13;    // \r
            case 't': return 9;     // \t
            case 'v': return 11;    // \v
            case 'f': return 12;    // \f
            case 'a': return 7;     // \a
            case 'b': return 8;     // \b
            case '?': return 63;    // \?
            case '\'': return 39;   // \'
            case '\"': return 34;   // \"
            case '\\': return 92;   // '\\'
            case 'x': // \xHH or \xH
            case 'u': // \uHHHH
            case 'U': // \UHHHHHHHH
                if (len > 2) {
                    return strtol(content + 2, NULL, 16);
                }
                return 0;
            default:
                return content[1]; // Fallback
        }
    }
    
    // Simple ASCII character
    return content[0];
}

int read_past_semicolon(tokenizer_token* token) {
	if (token->token == SEMICOLON) {
		// read next token
		token = tokenizer_next(token);
	}
	return 1;
}

int is_static_assert_token(tokenizer_token* token) {
	if (token == NULL || token->token != IDENTIFIER) {
		return 0;
	}

	return strcmp(token->text, "_Static_assert") == 0 ||
		strcmp(token->text, "static_assert") == 0;
}

int read_static_assert_statement(tokenizer_token* token) {
	if (is_static_assert_token(token) == 0) {
		return 0;
	}

	token = tokenizer_next(token);
	if (token == NULL || token->token != LEFT_PARAM) {
		printf("err: expected '(' after static assert\n");
		return 0;
	}

	if (read_balanced_tokens(token, LEFT_PARAM, RIGHT_PARAM) != 1) {
		printf("err: failed to read static assert expression\n");
		return 0;
	}

	token = tokenizer_next(token);
	if (token == NULL || token->token != SEMICOLON) {
		printf("err: expected ';' after static assert\n");
		return 0;
	}
	return 1;
}

static int g_next_int32 = 0;

int next_int32() {
	// Global rather than static-local so self-compiled output does not reset labels per call.
	return g_next_int32++;
}

static void import_include_defines(tokenizer_token* target_token, tokenizer_token* include_token) {
	preprocessor_context* target_context = NULL;
	preprocessor_context* include_context = NULL;

	if (target_token == NULL ||
		include_token == NULL ||
		target_token->preprocessor_context == NULL ||
		include_token->preprocessor_context == NULL) {
		return;
	}

	target_context = (preprocessor_context*)target_token->preprocessor_context;
	include_context = (preprocessor_context*)include_token->preprocessor_context;
	if (target_context->defines == NULL || include_context->defines == NULL) {
		return;
	}

	for (int i = 0; i < include_context->defines->length; i++) {
		// Included headers may define constants needed after the include token is closed.
		variable_def* include_define = (variable_def*)list_get(include_context->defines, i);
		int exists = 0;

		if (include_define == NULL || include_define->name == NULL) {
			continue;
		}

		for (int j = 0; j < target_context->defines->length; j++) {
			variable_def* target_define = (variable_def*)list_get(target_context->defines, j);
			if (target_define != NULL &&
				target_define->name != NULL &&
				strcmp(target_define->name, include_define->name) == 0) {
				exists = 1;
				break;
			}
		}

		if (exists != 0) {
			continue;
		}

		variable_def* define_copy = variable_def_create();
		if (define_copy == NULL) {
			continue;
		}
		if (variable_def_copy(include_define, define_copy) != AST_SUCCESS) {
			variable_def_destroy(define_copy);
			continue;
		}
		preprocessor_add_define(target_token, define_copy);
	}
}

const int MAX_COMMENT_LENGTH = 4048;
void read_until_next_basic_block(tokenizer_token* token, char** pcomment, tokens t1, tokens t2) {
	if (pcomment == NULL) return;
	if (token == NULL) return;
	if (*pcomment != NULL) return;

	// in the case of error, semanticizer will try to 'recover' by reading through the failing basic block
	char comment_content[4048] = { 0 };

	// read until the next basic block (eg. { or ; or EOF)
	int end_of_comment = 0;
	while (token != NULL && 
			token->token != END_OF_FILE && 
			token->token != t1 &&
			token->token != t2) {
		// add to the comment
		if (end_of_comment == 0 && strlen(comment_content) + strlen(token->text) < MAX_COMMENT_LENGTH) {
			strcat_s(comment_content, MAX_COMMENT_LENGTH, token->text);
			if (strlen(comment_content) < MAX_COMMENT_LENGTH) strcat_s(comment_content, MAX_COMMENT_LENGTH, " ");
		}
		else end_of_comment = 1;

		// get next token
		token = tokenizer_next(token);
	}

	// no comment content, return
	if (strlen(comment_content) <= 0) return;

	// create a comment basic block and return
	(*pcomment) = (char*)malloc(strlen(comment_content) + 1);
	if (*pcomment == NULL) return;
	strcpy_s(*pcomment, strlen(comment_content) + 1, comment_content);
}

void read_until_end_of_method(tokenizer_token* token) {
	if (token == NULL) return;
	if (token->token != LEFT_CURLYBRACE) return;

	// read until the matching curly braces
	int count = 0;
	while (token != NULL && token->token != END_OF_FILE) {
		// check if stil in method body
		if (token->token == LEFT_CURLYBRACE) {
			count++;
		}
		else if (token->token == RIGHT_CURLYBRACE) {
			count--;
			if (count <= 0) break; // end of method
		}

		// get next token
		token = tokenizer_next(token);
	}
}

//
// factory methods
// 

// create
semanticizer_context* semanticizer_create() {
	// create a new context
	semanticizer_context* context = (semanticizer_context*)malloc(sizeof(semanticizer_context));
	if (context == NULL) return NULL;
	context->all_types = list_create(10);
	context->all_functions = list_create(10);
	context->all_variables = list_create(10);
	context->pragma_once_files = list_create(10);
	return context;
}

// destroy
void semanticizer_destroy(semanticizer_context* context) {
	if (context == NULL) return;
	// destroy the lists (first iterate through and destroy the items)

	// types
	for (int i = 0; i < context->all_types->length; i++) {
		type_def* type = (type_def*)list_get(context->all_types, i);
		type_def_destroy(type, 0 /* keep members */);
	}
	list_destroy(context->all_types);
	// functions
	for (int i = 0; i < context->all_functions->length; i++) {
		function_def* function = (function_def*)list_get(context->all_functions, i);
		function_def_destroy(function);
	}
	list_destroy(context->all_functions);
	// variables
	for (int i = 0; i < context->all_variables->length; i++) {
		variable_def* variable = (variable_def*)list_get(context->all_variables, i);
		variable_def_destroy(variable);
	}
	list_destroy(context->all_variables);
	// pragma once files (owned strings)
	if (context->pragma_once_files != NULL) {
		for (int i = 0; i < context->pragma_once_files->length; i++) {
			char* path = (char*)list_get(context->pragma_once_files, i);
			if (path != NULL) free(path);
		}
		list_destroy(context->pragma_once_files);
	}
	// free the context
	free(context);
}

// #pragma once helpers
static int semanticizer_is_pragma_once(semanticizer_context* ctx, const char* file_path) {
	char canonical[260];
	if (ctx == NULL || ctx->pragma_once_files == NULL || file_path == NULL) return 0;
	// Canonical lower-case paths make pragma-once checks stable across relative include spellings.
	if (_fullpath(canonical, file_path, sizeof(canonical)) == NULL) return 0;
	_strlwr_s(canonical, sizeof(canonical));
	for (int i = 0; i < ctx->pragma_once_files->length; i++) {
		char* stored = (char*)list_get(ctx->pragma_once_files, i);
		if (stored != NULL && strcmp(stored, canonical) == 0) return 1;
	}
	return 0;
}

static void semanticizer_mark_pragma_once(semanticizer_context* ctx, const char* file_path) {
	char canonical[260];
	if (ctx == NULL || ctx->pragma_once_files == NULL || file_path == NULL) return;
	if (_fullpath(canonical, file_path, sizeof(canonical)) == NULL) return;
	_strlwr_s(canonical, sizeof(canonical));
	if (semanticizer_is_pragma_once(ctx, file_path)) return;
	char* copy = (char*)malloc(strlen(canonical) + 1);
	if (copy == NULL) return;
	strcpy_s(copy, strlen(canonical) + 1, canonical);
	list_add(ctx->pragma_once_files, copy);
}

// copy
void expression_def_copy_from_partial_declaration(expression_def* exp, partial_declaration* dec) {
	if (exp == NULL || dec == NULL) return;
	// operand
	if (strlen(dec->variable_name) > 0) {
		exp->operand = (char*)malloc(strlen(dec->variable_name) + 1);
		if (exp->operand == NULL) return;
		strcpy_s(exp->operand, strlen(dec->variable_name) + 1, dec->variable_name);
	}
	// modifiers
	if (dec->dereference_count > 0) {
		// todo this needs a check to ensure it does not exceed the max
		exp->modifier |= expression_operand_modifier_dereference;
		exp->dereference_count = dec->dereference_count;
	}
	// operand type
	if (dec->is_function == 1) {
		exp->kind = expression_kind_function;
	}
	else {
		exp->kind = expression_kind_variable;
	}
}

void variable_collection_copy_from_partial_declaration(variable_collection* member, partial_declaration* dec) {
	if (member == NULL || dec == NULL) return;
	// name
	member->variable->name = (char*)malloc(strlen(dec->variable_name) + 1);
	if (member->variable->name == NULL) return;
	strcpy_s(member->variable->name, strlen(dec->variable_name) + 1, dec->variable_name);
	// type name
	member->variable->type_name = (char*)malloc(strlen(dec->type_name) + 1);
	if (member->variable->type_name == NULL) return;
	strcpy_s(member->variable->type_name, strlen(dec->type_name) + 1, dec->type_name);
	// is_reference
	member->variable->dereference_count = dec->dereference_count;
}

void type_def_copy_from_partial_declaration(type_def* type, partial_declaration* dec) {
	if (type == NULL || dec == NULL) return;
	if (dec->has_struct != 0) type->kind |= type_kind_struct;
	if (dec->has_union != 0) type->kind |= type_kind_union;
	if (dec->has_enum != 0) type->kind |= type_kind_enum;
	type->full_name = (char*)malloc(strlen(dec->type_name) + 1);
	if (type->full_name == NULL) return;
	strcpy_s(type->full_name, strlen(dec->type_name) + 1, dec->type_name);
}

void function_def_copy_from_partial_declaration(function_def* function, partial_declaration* dec) {
	if (function == NULL || dec == NULL) return;
	// name
	function->name = (char*)malloc(strlen(dec->variable_name) + 1);
	if (function->name == NULL) return;
	strcpy_s(function->name, strlen(dec->variable_name) + 1, dec->variable_name);
	// return type
	function->return_type = (char*)malloc(strlen(dec->type_name) + 1);
	if (function->return_type == NULL) return;
	strcpy_s(function->return_type, strlen(dec->type_name) + 1, dec->type_name);
	// return type reference count
	function->return_dereference_count = dec->dereference_count;
}

void variable_collection_copy_from_type(variable_collection* members, type_def* type) {
	if (members == NULL || type == NULL) return;
	// for each of the names, create a new variable of this type
	variable_collection* cur = type->names;
	while (cur != NULL) {
		if (members->variable != NULL && 
			members->variable->name != NULL) {
			// add a new member
			members->next = variable_collection_create();
			members = members->next;
		}
		if (members->variable == NULL) return;
		// copy details of the variable over
		if (variable_def_copy(cur->variable, members->variable) != AST_SUCCESS) {
			return;
		}
		// copy the type name
		members->variable->type_name = (char*)malloc(strlen(type->full_name) + 1);
		if (members->variable->type_name == NULL) return;
		strcpy_s(members->variable->type_name, strlen(type->full_name) + 1, type->full_name);
		// advance
		cur = cur->next;
	}
}

//
// parsing functions
//

int read_function_definition(semanticizer_context* context, function_def* function, tokenizer_token* token);
int read_enum_definition(semanticizer_context* context, type_def* type, tokenizer_token* token);
int read_struct_or_union_definition(semanticizer_context* context, type_def* type, tokenizer_token* token);
basic_block* read_one_basic_block(semanticizer_context* context, tokenizer_token* token, int top_level_statement);
int read_multiple_basic_blocks(semanticizer_context* context, list* basic_blocks, tokenizer_token* token);
static int read_switch_case_blocks(semanticizer_context* context, list* basic_blocks, tokenizer_token* token);

int read_balanced_tokens(tokenizer_token* token, tokens open_token, tokens close_token) {
	if (token == NULL || token->token != open_token) return 0;

	int depth = 1;
	while (depth > 0) {
		token = tokenizer_next(token);
		if (token == NULL) return 0;
		if (token->token == open_token) depth++;
		else if (token->token == close_token) depth--;
	}

	return 1;
}

int append_type_members(type_def* type, variable_collection** members_tail, variable_collection* inner_members) {
	if (type == NULL) return 0;
	if (inner_members == NULL) return 1;

	int slot_number = *members_tail != NULL ? (*members_tail)->slot_number : 0;
	if ((type->kind & type_kind_union) == 0 && type->members != NULL) {
		slot_number++;
	}

	// Union members share a slot; struct members advance slots in declaration order.
	variable_collection* cur = inner_members;
	while (cur != NULL) {
		cur->slot_number = slot_number;
		if ((type->kind & type_kind_union) == 0) slot_number++;
		cur = cur->next;
	}

	if (type->members != NULL) {
		if (*members_tail == NULL) {
			printf("err: internal error\n");
			return 0;
		}
		(*members_tail)->next = inner_members;
	}
	else {
		type->members = inner_members;
	}

	*members_tail = type->members;
	while (*members_tail != NULL && (*members_tail)->next != NULL) {
		*members_tail = (*members_tail)->next;
	}

	return 1;
}

int read_enum_members_from_include(type_def* type, variable_collection** members_tail, tokenizer_token* token) {
	if (type == NULL || *members_tail == NULL || token == NULL) return 0;

	if (token->token == START_OF_FILE) {
		token = tokenizer_next(token);
	}

	while (token->token != INVALID && token->token != END_OF_FILE) {
		switch (token->token) {
		case PRE_PROCESSOR: {
			tokenizer_token* include_token = preprocessor_open_include(token);
			if (include_token != NULL) {
				if (read_enum_members_from_include(type, members_tail, include_token) != 1) {
					tokenizer_close(include_token);
					return 0;
				}
				tokenizer_close(include_token);
			}
			break;
		}

		case IDENTIFIER:
			if ((*members_tail)->variable->name != NULL) {
				(*members_tail)->next = variable_collection_create();
				*members_tail = (*members_tail)->next;
			}

			(*members_tail)->variable->name = (char*)malloc(strlen(token->text) + 1);
			if ((*members_tail)->variable->name == NULL) return 0;
			strcpy_s((*members_tail)->variable->name, strlen(token->text) + 1, token->text);

			(*members_tail)->variable->type_name = (char*)malloc(strlen(type->full_name) + 1);
			if ((*members_tail)->variable->type_name == NULL) return 0;
			strcpy_s((*members_tail)->variable->type_name, strlen(type->full_name) + 1, type->full_name);
			break;

		case COMMA:
		case SEMICOLON:
			break;

		case ASSIGNMENT:
			if (strlen(token->text) != 1 || token->text[0] != '=') {
				printf("err: expected '=' found '%s'\n", token->text);
				return 0;
			}

			(*members_tail)->variable->assignment_operator = (char*)malloc(strlen(token->text) + 1);
			if ((*members_tail)->variable->assignment_operator == NULL) return 0;
			strcpy_s((*members_tail)->variable->assignment_operator, strlen(token->text) + 1, token->text);

			token = tokenizer_next(token);
			(*members_tail)->variable->initialization_expression = read_expression(token);
			continue;

		default:
			printf("err: unexpected token '%s'\n", token->text);
			return 0;
		}

		token = tokenizer_next(token);
	}

	return 1;
}

int read_type_members_from_include(semanticizer_context* context, type_def* type, variable_collection** members_tail, tokenizer_token* token) {
	if (context == NULL || type == NULL || token == NULL) return 0;

	if (token->token == START_OF_FILE) {
		token = tokenizer_next(token);
	}

	while (token->token != INVALID && token->token != END_OF_FILE) {
		if (token->token == PRE_PROCESSOR) {
			tokenizer_token* include_token = preprocessor_open_include(token);
			if (include_token != NULL) {
				if (read_type_members_from_include(context, type, members_tail, include_token) != 1) {
					tokenizer_close(include_token);
					return 0;
				}
				tokenizer_close(include_token);
			}
			token = tokenizer_next(token);
			continue;
		}
		else if (is_static_assert_token(token) != 0) {
			if (read_static_assert_statement(token) != 1) {
				printf("err: failed to read static assert\n");
				return 0;
			}
			token = tokenizer_next(token);
			continue;
		}

		partial_declaration dec;
		partial_declaration_initialize(&dec);
		partial_declaration_type dec_type = partial_declaration_parse(&dec, token);

		variable_collection* inner_members = NULL;
		type_def* inner_type = NULL;
		function_def* inner_func = NULL;
		switch (dec_type) {
		case partial_declaration_type_label:
		case partial_declaration_type_variable:
			inner_members = variable_collection_create();
			variable_collection_copy_from_partial_declaration(inner_members, &dec);
			if (read_single_type_variable_list(inner_members, token) != 1) {
				printf("err: failed to read inner members\n");
				variable_collection_destroy(inner_members);
				return 0;
			}
			break;

		case partial_declaration_type_type:
			inner_type = type_def_create();
			type_def_copy_from_partial_declaration(inner_type, &dec);
			inner_type->kind |= type_kind_inner_type;

			if (dec.has_enum != 0) {
				if (read_enum_definition(context, inner_type, token) != 1) {
					printf("err: failed to read enum definition\n");
					return 0;
				}
			}
			else if (dec.has_struct != 0 || dec.has_union != 0) {
				if (read_struct_or_union_definition(context, inner_type, token) != 1) {
					printf("err: failed to read type definition\n");
					return 0;
				}
			}
			else {
				printf("err: unexpected type\n");
				return 0;
			}

			if (inner_type->names != NULL) {
				inner_members = variable_collection_create();
				variable_collection* cur = inner_members;
				variable_collection* cur_name = inner_type->names;
				while (cur_name != NULL) {
					if (cur->variable->name != NULL) {
						cur->next = variable_collection_create();
						cur = cur->next;
					}
					if (variable_collection_copy(cur_name, cur) != AST_SUCCESS) {
						return 0;
					}
					if (inner_type->full_name != NULL) {
						cur->variable->type_name = (char*)malloc(strlen(inner_type->full_name) + 1);
						if (cur->variable->type_name == NULL) return 0;
						strcpy_s(cur->variable->type_name, strlen(inner_type->full_name) + 1, inner_type->full_name);
					}
					cur_name = cur_name->next;
				}
			}
			else if (inner_type->kind & type_kind_struct ||
				inner_type->kind & type_kind_union) {
				variable_collection* inner_type_cur = inner_type->members;
				variable_collection* inner_member_cur = NULL;
				while (inner_type_cur != NULL) {
					if (inner_members == NULL) {
						inner_members = variable_collection_create();
						inner_member_cur = inner_members;
					}
					else {
						inner_member_cur->next = variable_collection_create();
						inner_member_cur = inner_member_cur->next;
					}
					if (variable_collection_copy(inner_type_cur, inner_member_cur) != AST_SUCCESS) {
						return 0;
					}
					inner_type_cur = inner_type_cur->next;
				}
			}
			break;

		case partial_declaration_type_function_pointer:
			inner_func = function_def_create();
			function_def_copy_from_partial_declaration(inner_func, &dec);
			inner_func->kind = function_kind_pointer;

			if (read_function_definition(context, inner_func, token) != 1) {
				printf("err: failed to read function definition\n");
				return 0;
			}

			if (token->token != RIGHT_PARAM) {
				printf("err: expected ')' found '%s'\n", token->text);
				return 0;
			}
			token = tokenizer_next(token);
			if (token->token != SEMICOLON) {
				printf("err: expected ';' found '%s'\n", token->text);
				return 0;
			}

			if (list_add(context->all_functions, inner_func) != 0) {
				function_def_destroy(inner_func);
				return 0;
			}

			inner_members = variable_collection_create();
			inner_members->variable->type_name = (char*)malloc(strlen(inner_func->name) + 1);
			if (inner_members->variable->type_name == NULL) return 0;
			strcpy_s(inner_members->variable->type_name, strlen(inner_func->name) + 1, inner_func->name);
			inner_members->variable->name = (char*)malloc(strlen(inner_func->name) + 1);
			if (inner_members->variable->name == NULL) return 0;
			strcpy_s(inner_members->variable->name, strlen(inner_func->name) + 1, inner_func->name);
			inner_members->variable->dereference_count = 1;

			inner_func = NULL;
			break;

		case partial_declaration_type_invalid:
		default:
			printf("err: failed to parse the declaration\n");
			return 0;
		}

		if (append_type_members(type, members_tail, inner_members) != 1) {
			return 0;
		}

		token = tokenizer_next(token);
	}

	return 1;
}

int read_multi_type_variable_list(semanticizer_context* context, variable_collection* members, tokenizer_token* token) {
	// read in a list of parameters
	// eg. void f(int, int, int a)
	
	// find the first available slot in the members list
	variable_collection* head = members;
	variable_collection* tail = head;
	while (tail != NULL && tail->next != NULL) tail = tail->next;
	char type_name[MAX_FULL_NAME_LENGTH] = { 0 };
	int prv_type_idx = 0;

	if (tail == NULL) return 0;

	if (token->token == LEFT_PARAM) {
		// advance
		token = tokenizer_next(token);
	}
	
	int was_identifier = 0;
	function_def* inner_func = NULL;
	expression_def* var_exp = NULL;
	expression_def* tmp_exp = NULL;
	while (1) {
		switch (token->token) {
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
		case IDENTIFIER:
			was_identifier = (token->token == IDENTIFIER);

			// Keep the last identifier split point so parameters may omit names.
			// set the previous end of the type_name
			prv_type_idx = (int)strlen(type_name);

			// add this to the current type_name
			if (strlen(type_name) > 0) strcat_s(type_name, MAX_FULL_NAME_LENGTH, " ");
			strcat_s(type_name, MAX_FULL_NAME_LENGTH, token->text);
			break;

		case LEFT_CURLYBRACE: {
			int brace_depth = 0;

			// Preserve inline anonymous type bodies in parameter declarations so
			// they round-trip during emit (for example: struct { ... } arg).
			do {
				if (strlen(type_name) > 0) strcat_s(type_name, MAX_FULL_NAME_LENGTH, " ");
				strcat_s(type_name, MAX_FULL_NAME_LENGTH, token->text);

				if (token->token == LEFT_CURLYBRACE) brace_depth++;
				else if (token->token == RIGHT_CURLYBRACE) brace_depth--;

				if (brace_depth == 0) {
					break;
				}

				token = tokenizer_next(token);
				if (token == NULL) return 0;
			} while (1);
			break;
		}

		case ASSIGNMENT:
			printf("err: unexpected assignment operator\n");
			return 0;

		case LEFT_BRACKET:
			// this is an array declaration
			token = tokenizer_next(token);
			if (token == NULL) return 0;
			tail->variable->kind = variable_kind_array_variable;
			// copy in the array size
			if (token->token != RIGHT_BRACKET) {
				// read expression
				tmp_exp = read_expression(token);
				if (tmp_exp == NULL) return 0;
				// add to list
				if (list_add(tail->variable->array_sizes, tmp_exp) != 0) {
					expression_def_destroy(tmp_exp);
					return 0;
				}
			}
			else {
				// this is empty
				tmp_exp = expression_def_create();
				if (tmp_exp == NULL) return 0;
				tmp_exp->kind = expression_kind_constant;
				tmp_exp->operand = (char*)malloc(1);
				if (tmp_exp->operand == NULL) {
					expression_def_destroy(tmp_exp);
					return 0;
				}
				strcpy_s(tmp_exp->operand, 1, "\0");
				// add to list
				if (list_add(tail->variable->array_sizes, tmp_exp) != 0) {
					expression_def_destroy(tmp_exp);
					return 0;
				}
			}
			// check that we are at the end
			if (token->token != RIGHT_BRACKET) {
				printf("err: expected ']' found '%s'\n", token->text);
				return 0;
			}
			break;

		case ASTERISK:
			// this is a pointer declaration
			tail->variable->dereference_count++;
			break;

		case ELLIPSIS:
		case DOTREFERENCE:
		case LEFT_PARAM:
		case RIGHT_PARAM:
		case COMMA:
			// this is the start of a new variable that is a function pointer 
			// OR
			// this is the end of the last variable
			// OR
			// this is varargs (eg. void f(int, ...))

			if (token->token == ELLIPSIS) {
				// varargs (eg. int f(int a, ...)) - single ELLIPSIS token
				tail->variable->kind = variable_kind_varargs;

				// read next token
				token = tokenizer_next(token);
				if (token == NULL) return 0;
			}
			else if (token->token == LEFT_PARAM) {
				// this is either a function pointer parameter or a grouped declarator such as int (*ptr)[4]
				token = tokenizer_next(token);
				if (token == NULL) return 0;

				if (token->token == ASTERISK) {
					int grouped_dereference_count = 0;
					do {
						grouped_dereference_count++;
						token = tokenizer_next(token);
						if (token == NULL) return 0;
					} while (token->token == ASTERISK);

					if (token->token != IDENTIFIER) {
						printf("err: expected identifier found '%s'\n", token ? token->text : "NULL");
						return 0;
					}

					char grouped_name[MAX_FULL_NAME_LENGTH];
					strcpy_s(grouped_name, MAX_FULL_NAME_LENGTH, token->text);

					token = tokenizer_next(token);
					if (token == NULL || token->token != RIGHT_PARAM) {
						printf("err: expected ')' found '%s'\n", token ? token->text : "NULL");
						return 0;
					}

					token = tokenizer_next(token);
					if (token == NULL) return 0;

					if (token->token != LEFT_PARAM) {
						tail->variable->dereference_count += grouped_dereference_count;
						prv_type_idx = (int)strlen(type_name);
						if (strlen(type_name) > 0) strcat_s(type_name, MAX_FULL_NAME_LENGTH, " ");
						strcat_s(type_name, MAX_FULL_NAME_LENGTH, grouped_name);
						was_identifier = 1;
						continue;
					}

					inner_func = function_def_create();
					if (inner_func == NULL) return 0;
					inner_func->kind = function_kind_pointer;

					inner_func->name = (char*)malloc(strlen(grouped_name) + 1);
					if (inner_func->name == NULL) {
						function_def_destroy(inner_func);
						return 0;
					}
					strcpy_s(inner_func->name, strlen(grouped_name) + 1, grouped_name);

					inner_func->return_type = (char*)malloc(strlen(type_name) + 1);
					if (inner_func->return_type == NULL) {
						function_def_destroy(inner_func);
						return 0;
					}
					strcpy_s(inner_func->return_type, strlen(type_name) + 1, type_name);
					inner_func->return_dereference_count = tail->variable->dereference_count + grouped_dereference_count;

					strcpy_s(type_name, MAX_FULL_NAME_LENGTH, grouped_name);
					prv_type_idx = (int)strlen(type_name);
					strcat_s(type_name, MAX_FULL_NAME_LENGTH, " ");
					strcat_s(type_name, MAX_FULL_NAME_LENGTH, grouped_name);
					was_identifier = 1;

					token = tokenizer_next(token);
					if (token == NULL) {
						function_def_destroy(inner_func);
						return 0;
					}
				}
				else {
					// this is a function pointer parameter using the last identifier as the function name
					inner_func = function_def_create();
					if (inner_func == NULL) return 0;
					inner_func->kind = function_kind_pointer;

					if (prv_type_idx >= 0) {
						// Extract the name part (text after the split point) into a temp buffer
						char split_name[MAX_FULL_NAME_LENGTH] = { 0 };
						int sn = 0;
						for (int j = prv_type_idx + 1; type_name[j] != '\0' && sn < MAX_FULL_NAME_LENGTH - 1; j++) {
							split_name[sn++] = type_name[j];
						}
						split_name[sn] = '\0';

						// Truncate type_name at the split point
						type_name[prv_type_idx] = '\0';

						// name
						inner_func->name = (char*)malloc(strlen(split_name) + 1);
						if (inner_func->name == NULL) return 0;
						strcpy_s(inner_func->name, strlen(split_name) + 1, split_name);
						// return type
						inner_func->return_type = (char*)malloc(strlen(type_name) + 1);
						if (inner_func->return_type == NULL) return 0;
						strcpy_s(inner_func->return_type, strlen(type_name) + 1, type_name);
						// reference count
						inner_func->return_dereference_count = tail->variable->dereference_count;

						// reduce the reference count for the variable, as it included the reference for the function pointer
						tail->variable->dereference_count--;

						// this is a function pointer parameter which should have the type and variable name be the same
						// prepare details for type_name and variable name
						strcpy_s(type_name, MAX_FULL_NAME_LENGTH, split_name);
						prv_type_idx = (int)strlen(type_name);
						strcat_s(type_name, MAX_FULL_NAME_LENGTH, " ");
						strcat_s(type_name, MAX_FULL_NAME_LENGTH, split_name);
						was_identifier = 1;
					}
				}
				
				// parse the function definition parameter
				if (read_function_definition(context, inner_func, token) != 1) {
					printf("err: failed to parse function definition\n");
					return 0;
				}

				// report inner_func
				if (list_add(context->all_functions, inner_func) != 0) {
					function_def_destroy(inner_func);
					return 0;
				}
				 
				// get next token to determine what is next
				token = tokenizer_next(token);
				if (token == NULL) return 0;
			}
			else if (token->token == ELLIPSIS) {
				// varargs (eg. int f(int a, ...)) - single ELLIPSIS token
				tail->variable->kind = variable_kind_varargs;

				// read next token
				token = tokenizer_next(token);
				if (token == NULL) return 0;
			}
			else if (token->token == DOTREFERENCE) {
				// varargs (eg. int f(int a, ...)) - three separate DOTREFERENCE tokens
				// check that there are 3 in a row
				token = tokenizer_next(token);
				if (token == NULL || token->token != DOTREFERENCE) {
					printf("err: expected '...' found '%s'\n", token ? token->text : "NULL");
					return 0;
				}
				token = tokenizer_next(token);
				if (token == NULL || token->token != DOTREFERENCE) {
					printf("err: expected '...' found '%s'\n", token ? token->text : "NULL");
					return 0;
				}
				// set as a varargs
				tail->variable->kind = variable_kind_varargs;

				// read next token
				token = tokenizer_next(token);
				if (token == NULL) return 0;
			}

			// split the type_name and variable name
			char var_name_buf[MAX_FULL_NAME_LENGTH] = { 0 };
			int has_var_name = 0;
			if (prv_type_idx == 0 || was_identifier == 0) {
				// there is no variable name
			}
			else if (prv_type_idx > 0) {
				// Extract the name part (text after the split point)
				int vn = 0;
				for (int j = prv_type_idx + 1; type_name[j] != '\0' && vn < MAX_FULL_NAME_LENGTH - 1; j++) {
					var_name_buf[vn++] = type_name[j];
				}
				var_name_buf[vn] = '\0';
				type_name[prv_type_idx] = '\0';
				has_var_name = 1;
			}

			// copy the type_name
			if (type_name != NULL && strlen(type_name) > 0) {
				tail->variable->type_name = (char*)malloc(strlen(type_name) + 1);
				if (tail->variable->type_name == NULL) return 0;
				strcpy_s(tail->variable->type_name, strlen(type_name) + 1, type_name);
			}

			// copy the variable name
			if (has_var_name != 0) {
				tail->variable->name = (char*)malloc(strlen(var_name_buf) + 1);
				if (tail->variable->name == NULL) return 0;
				strcpy_s(tail->variable->name, strlen(var_name_buf) + 1, var_name_buf);
			}

			// set the initialization expression
			if (var_exp != NULL) {
				tail->variable->initialization_expression = var_exp;
				var_exp = NULL;
			}

			// check if this is our last, or more to come
			if (token->token == RIGHT_PARAM) {
				return 1;
			}
			else {
				// add a new member
				int slot_number = tail->slot_number;
				tail->next = variable_collection_create();
				tail = tail->next;
				tail->slot_number = slot_number + 1;
			}

			// reset
			type_name[0] = '\0';
			was_identifier = 0;

			break;

		case SEMICOLON:
			// done
			return 1;

		default:
			printf("err: unexpected token '%s'\n", token->text);
			return 0;
		}

		// get next token
		token = tokenizer_next(token);
	}
}

int read_single_type_variable_list(variable_collection* members, tokenizer_token* token) {
	// eg. int a, b, c;
	// prepopulated with type_name="int" and variable_name="a"
	if (members == NULL || members->variable == NULL) return 0;

	// read until ';'
	variable_collection* head = NULL;
	variable_collection* tail = NULL;
	head = tail = members;

	// read the member definitions
	int dereference_count = members->variable->dereference_count;
	expression_def* tmp_exp = NULL;
	while (1) {
		switch (token->token) {
		case IDENTIFIER:
			// add a new variable (or use the first unused)
			if (tail->variable->name != NULL) {
				tail->next = variable_collection_create();
				tail = tail->next;
			}

			// set details
			tail->variable->dereference_count = dereference_count;

			// capture the variable name
			tail->variable->name = (char*)malloc(strlen(token->text) + 1);
			if (tail->variable->name == NULL) return 0;
			strcpy_s(tail->variable->name, strlen(token->text) + 1, token->text);

			// capture the type_name
			if (head->variable->type_name != NULL) {
				tail->variable->type_name = (char*)malloc(strlen(head->variable->type_name) + 1);
				if (tail->variable->type_name == NULL) return 0;
				strcpy_s(tail->variable->type_name, strlen(head->variable->type_name) + 1, head->variable->type_name);
			}

			break;

		case LEFT_BRACKET:
			// this is an array declaration
			token = tokenizer_next(token);
			if (token == NULL) return 0;
			tail->variable->kind = variable_kind_array_variable;
			// copy in the array size
			if (token->token != RIGHT_BRACKET) {
				// read expression
				tmp_exp = read_expression(token);
				if (tmp_exp == NULL) return 0;
				// add to list
				if (list_add(tail->variable->array_sizes, tmp_exp) != 0) {
					expression_def_destroy(tmp_exp);
					return 0;
				}
			}
			else {
				// this is empty
				tmp_exp = expression_def_create();
				if (tmp_exp == NULL) return 0;
				tmp_exp->kind = expression_kind_constant;
				tmp_exp->operand = (char*)malloc(1);
				if (tmp_exp->operand == NULL) {
					expression_def_destroy(tmp_exp);
					return 0;
				}
				strcpy_s(tmp_exp->operand, 1, "\0");
				// add to list
				if (list_add(tail->variable->array_sizes, tmp_exp) != 0) {
					expression_def_destroy(tmp_exp);
					return 0;
				}
			}
			if (token->token != RIGHT_BRACKET) {
				printf("err: expected ']' found '%s'\n", token->text);
				return 0;
			}
			break;

		case ASSIGNMENT:
		case COLON:
			// read the initialization expression
			// colon: in structs, a bit field is defined like (int a : 1;)

			// capture the assignment operator
			tail->variable->assignment_operator = (char*)malloc(strlen(token->text) + 1);
			if (tail->variable->assignment_operator == NULL) return 0;
			strcpy_s(tail->variable->assignment_operator, strlen(token->text) + 1, token->text);
			
			// this can be a more complex expression (not just a number)
			token = tokenizer_next(token);
			tail->variable->initialization_expression = read_expression(token);

			if (tail->variable->initialization_expression == NULL) {
				printf("err: failed to read initialization expression\n");
				return 0;
			}

			if (token->token == SEMICOLON || token->token == RIGHT_PARAM) {
				// end of the list
				return 1;
			}

			break;

		case ASTERISK:
			// this is a pointer declaration
			dereference_count++;
			break;

		case COMMA:
			// clear dereference count
			dereference_count = 0;
			break;

		case RIGHT_PARAM:
		case SEMICOLON:
			// complete - read type until ';' or ')' in the case of a for statement
			return 1;

		default:
			printf("err: unexpected token '%s'\n", token->text);
			return 0;
		}

		// get next token
		token = tokenizer_next(token);
	}

	return 0;
}

expression_def* read_basic_block_expression(semanticizer_context* context, expression_def* exp, tokenizer_token* token) {
	if (exp == NULL) return NULL;

	// check if this is an array access
	if (token->token == LEFT_BRACKET) {
		// this is an array access
		exp->kind = expression_kind_variable;
		exp->array_details = read_expression_list(token);

		// check if this is an array accessing a function
		if (token->token == LEFT_PARAM && exp->operand != NULL) {
			exp->kind = expression_kind_function;
		}
	}

	// check if this is a function call
	if (exp->kind & expression_kind_function) {
		// read the parameters
		exp->function_parameters = read_expression_list(token);
	}

	// handle postfix subscript after function call (e.g. strstr(...)[0])
	if (exp->kind == expression_kind_function && token->token == LEFT_BRACKET) {
		exp->array_details = read_expression_list(token);
	}

	// handle postfix member access after function call (e.g. get_foo()->bar)
	if (exp->kind == expression_kind_function &&
		(token->token == DEREFERENCE || token->token == DOTREFERENCE)) {
		exp->operator = (char*)malloc(strlen(token->text) + 1);
		if (exp->operator == NULL) return NULL;
		strcpy_s(exp->operator, strlen(token->text) + 1, token->text);
		token = tokenizer_next(token);
		exp->right = read_expression_allow_comma(token);
		return exp;
	}

	// which type of expression
	if (token->token == DEREFERENCE ||
		token->token == DOTREFERENCE ||
		token->token == ASSIGNMENT) {
		// this is an expression
		if (exp->kind == expression_kind_none) exp->kind = expression_kind_variable;

		// set the operator
		exp->operator = (char*)malloc(strlen(token->text) + 1);
		if (exp->operator == NULL) return NULL;
		strcpy_s(exp->operator, strlen(token->text) + 1, token->text);

		// read next token
		token = tokenizer_next(token);

		// read the expression into the right side of the expression
		exp->right = read_expression_allow_comma(token);
	}
	else if (token->token == OPERATOR) {
		// this is either a++ or ++a
		exp->kind = expression_kind_variable;

		// check if a variable has been captured
		if (exp->operand != NULL && strlen(exp->operand) > 0) {
			// the operand is captured, so need to set the appropriate modifier
			if (strcmp(token->text, "++") == 0) {
				exp->modifier |= expression_operand_modifier_post_increment;
			}
			else if (strcmp(token->text, "--") == 0) {
				exp->modifier |= expression_operand_modifier_post_decrement;
			}
			else {
				printf("err: unexpected operator '%s'\n", token->text);
				expression_def_destroy(exp);
				return NULL;
			}
			// read next token
			token = tokenizer_next(token);

			exp->right = NULL;

			if (token->token == ASSIGNMENT) {
				if (exp->operator != NULL) {
					printf("err: unexpected assignment operator\n");
					expression_def_destroy(exp);
					return NULL;
				}
				// add to the current expression
				exp->operator = (char*)malloc(strlen(token->text) + 1);
				if (exp->operator == NULL) return NULL;
				strcpy_s(exp->operator, strlen(token->text) + 1, token->text);
				// get next token
				token = tokenizer_next(token);
			}

			if (token->token != SEMICOLON) {
				// read the rest of the expression
				exp->right = read_expression_allow_comma(token);
			}
		}
		else {
			// this is ++a so just start over and read the expression
			// but keep the dereference count (eg. *++a)
			int dereference_count = exp->dereference_count;
			expression_def_destroy(exp);

			// read the expression
			exp = read_expression_allow_comma(token);
			if (exp == NULL) return NULL;

			// add back (if applicable)
			if (dereference_count > 0) {
				// either add to the root or left (the first variable)
				if (exp->kind == expression_kind_variable) {
					exp->dereference_count += dereference_count;
					exp->modifier |= expression_operand_modifier_dereference;
				}
				else if (exp->left != NULL && exp->left->kind == expression_kind_variable) {
					exp->left->dereference_count += dereference_count;
					exp->left->modifier |= expression_operand_modifier_dereference;
				}
			}
		}
	}
	else if (exp->modifier & expression_operand_modifier_dereference) {
		// this is a dereference (eg. *(&a) = ...)
		exp->kind = expression_kind_variable;
		exp->right = read_expression(token);
	}
	else if (token->token == SEMICOLON && exp->operand != NULL) {
		// this is a macro
		//  eg. DO_THIS_THING;
		exp->kind = expression_kind_macro;
	}
	else if (token->token == END_OF_FILE) {
		// done
	}
	else {
		if (exp->operand != NULL ||
			exp->operator != NULL) {
			printf("err: unexpected expression '%s'\n", token->text);
			expression_def_destroy(exp);
			return NULL;
		}
		// this is the start of an expression, so start over
		expression_def_destroy(exp);

		// read the expression
		exp = read_expression(token);
		if (exp == NULL) return NULL;
	}

	// ensure this is a semicolon
	if (token->token != SEMICOLON && token->token != END_OF_FILE) {
		printf("err: expected ';' or EOF found '%s'\n", token->text);
		expression_def_destroy(exp);
		return NULL;
	}

	return exp;
}

int read_enum_definition(semanticizer_context* context, type_def* type, tokenizer_token* token) {
	// read the enum definition
	// eg. enum foo { a, b, c };
	// prepopulated with type_name="enum foo"
	if (type == NULL) return 0;
	if ((type->kind & type_kind_enum) == 0 || 
		type->kind & type_kind_struct || 
		type->kind & type_kind_union) return 0;

	if (token->token != LEFT_CURLYBRACE) {
		printf("err: expected '{' found '%s'\n", token->text);
		return 0;
	}
	token = tokenizer_next(token);

	// parse the enum values
	type->members = variable_collection_create();
	variable_collection* members_tail = type->members;
	while (1) {
		switch (token->token) {
		case PRE_PROCESSOR:
		{
			tokenizer_token* include_token = preprocessor_open_include(token);
			if (include_token != NULL) {
				if (read_enum_members_from_include(type, &members_tail, include_token) != 1) {
					tokenizer_close(include_token);
					return 0;
				}
				tokenizer_close(include_token);
			}
			break;
		}
		case IDENTIFIER:
			// enum value
			if (members_tail->variable->name != NULL) {
				// add a new variable
				members_tail->next = variable_collection_create();
				members_tail = members_tail->next;
			}

			// add to the current member
			members_tail->variable->name = (char*)malloc(strlen(token->text) + 1);
			if (members_tail->variable->name == NULL) return 0;
			strcpy_s(members_tail->variable->name, strlen(token->text) + 1, token->text);
			members_tail->variable->type_name = (char*)malloc(strlen(type->full_name) + 1);
			if (members_tail->variable->type_name == NULL) return 0;
			strcpy_s(members_tail->variable->type_name, strlen(type->full_name) + 1, type->full_name);
			break;

		case COMMA:
			// separator
			break;

		case ASSIGNMENT:
			// the enum value has a value
			if (strlen(token->text) != 1 || token->text[0] != '=') {
				printf("err: expected '=' found '%s'\n", token->text);
				return 0;
			}

			// add the assignment operator
			members_tail->variable->assignment_operator = (char*)malloc(strlen(token->text) + 1);
			if (members_tail->variable->assignment_operator == NULL) return 0;
			strcpy_s(members_tail->variable->assignment_operator, strlen(token->text) + 1, token->text);

			// read expression
			token = tokenizer_next(token);
			members_tail->variable->initialization_expression = read_expression(token);

			continue;

		case RIGHT_CURLYBRACE:
			// end of enum - read in the names
			token = tokenizer_next(token);
			variable_collection* names = variable_collection_create();
			if (read_single_type_variable_list(names, token) != 1) {
				printf("err: failed to read enum names\n");
				variable_collection_destroy(names);
				return 0;
			}

			// add as names of the enum
			type->names = NULL;
			if (names->variable->name != NULL) {
				type->names = names;
			}
			else {
				// cleanup
				variable_collection_destroy(names);
			}

			// add to global define table
			variable_collection* cur = type->members;
			while (cur != NULL) {
				if (cur->variable->name != NULL) {
					// add to global define table
					variable_def* variable = variable_def_create();
					if (variable == NULL) {
						cur = cur->next;
						continue;
					}
					// copy details
					if (variable_def_copy(cur->variable, variable) != AST_SUCCESS) {
						variable_def_destroy(variable);
						cur = cur->next;
						continue;
					}
					variable->kind = variable_kind_define;
					// add to the list
					if (list_add(context->all_variables, variable) != 0) {
						variable_def_destroy(variable);
						cur = cur->next;
						continue;
					}

					// add to the preprocessor logic
					// make a copy of the variable
					variable_def* define = variable_def_create();
					if (define == NULL) {
						cur = cur->next;
						continue;
					}
					if (variable_def_copy(variable, define) != AST_SUCCESS) {
						variable_def_destroy(define);
						cur = cur->next;
						continue;
					}
					preprocessor_add_define(token, define);
				}

				// advance
				cur = cur->next;
			}

			// register the type
			if (list_add(context->all_types, type) != 0) {
				type_def_destroy(type, 0);
				return 0;
			}

			return 1;

		default:
			printf("err: unexpected token '%s'\n", token->text);
			return 0;
		}

		// read next token
		token = tokenizer_next(token);
	}
}

int read_struct_or_union_definition(semanticizer_context* context, type_def* type, tokenizer_token* token) {
	// this method is called recursively to read inner type definitions
	// eg. struct foo { int a; int b; };
	// prepopulated with type_name="struct foo"
	if (type == NULL) return 0;
	if ((type->kind & type_kind_struct && type->kind & type_kind_union) || type->kind & type_kind_enum) return 0;

	// parse type members
	variable_collection* members_tail = NULL;
	function_def* inner_func = NULL;
	while (1) {
		// get the next token
		token = tokenizer_next(token);

		// exit when done
		if (token->token == INVALID || token->token == END_OF_FILE) {
			printf("err: invalid token\n");
			return 0;
		}

		if (token->token == RIGHT_CURLYBRACE) {
			// end of type
			token = tokenizer_next(token);

			// end of type - read in the names
			variable_collection* names = variable_collection_create();
			if (read_single_type_variable_list(names, token) != 1) {
				printf("err: failed to read type names\n");
				variable_collection_destroy(names);
				return 0;
			}

			// add as names of the type
			if (names->variable->name != NULL) {
				type->names = names;
			}
			else {
				// cleanup
				variable_collection_destroy(names);
			}

			// register the type
			if (list_add(context->all_types, type) != 0) {
				type_def_destroy(type, 0);
				return 0;
			}

			// return type
			return 1;
		}
		else if (token->token == PRE_PROCESSOR) {
			tokenizer_token* include_token = preprocessor_open_include(token);
			if (include_token != NULL) {
				if (read_type_members_from_include(context, type, &members_tail, include_token) != 1) {
					tokenizer_close(include_token);
					return 0;
				}
				tokenizer_close(include_token);
			}

			continue;
		}
		else if (is_static_assert_token(token) != 0) {
			if (read_static_assert_statement(token) != 1) {
				printf("err: failed to read static assert\n");
				return 0;
			}
			continue;
		}

		// start parsing to determine what type of partial partial type
		partial_declaration dec;
		partial_declaration_initialize(&dec);
		partial_declaration_type dec_type = partial_declaration_parse(&dec, token);

		variable_collection* inner_members = NULL;
		type_def* inner_type = NULL;
		switch (dec_type) {
		case partial_declaration_type_invalid:
			printf("err: failed to parse the declaration\n");
			return 0;

		case partial_declaration_type_label:
		case partial_declaration_type_variable:
			// parse the variables
			// label: in this context, this is a bit filed variable (eg. int a : 3;)
			// copy the details of partial_declaration to a variable_collection
			inner_members = variable_collection_create();
			variable_collection_copy_from_partial_declaration(inner_members, &dec);

			if (read_single_type_variable_list(inner_members, token) != 1) {
				printf("err: failed to read inner members\n");
				variable_collection_destroy(inner_members);
				return 0;
			}
			break;

		case partial_declaration_type_type:
			// parse the type 

			// initialize with the partial declaration details
			inner_type = type_def_create();
			type_def_copy_from_partial_declaration(inner_type, &dec);

			// set as inner type
			inner_type->kind |= type_kind_inner_type;

			// parse this type
			if (dec.has_enum != 0) {
				if (read_enum_definition(context, inner_type, token) != 1) {
					printf("err: failed to read enum definition\n");
					return 0;
				}
			}
			else if (dec.has_struct != 0 || dec.has_union != 0) {
				if (read_struct_or_union_definition(context, inner_type, token) != 1) {
					printf("err: failed to read type definition\n");
					return 0;
				}
			}
			else {
				printf("err: unexpected type\n");
				return 0;
			}

			// if there is a variable name add these members to this type
			if (inner_type->names != NULL) {
				// add this type to the context 

				// add a variable for each name to the outer type
				inner_members = variable_collection_create();
				variable_collection* cur = inner_members;
				variable_collection* cur_name = inner_type->names;
				while (cur_name != NULL) {
					if (cur->variable->name != NULL) {
						cur->next = variable_collection_create();
						cur = cur->next;
					}
					// copy details
					if (variable_collection_copy(cur_name, cur) != AST_SUCCESS) {
						return 0;
					}
					// include type_name
					if (inner_type->full_name != NULL) {
						cur->variable->type_name = (char*)malloc(strlen(inner_type->full_name) + 1);
						if (cur->variable->type_name == NULL) return 0;
						strcpy_s(cur->variable->type_name, strlen(inner_type->full_name) + 1, inner_type->full_name);
					}

					// advance
					cur_name = cur_name->next;
				}

			}
			else if (inner_type->kind & type_kind_struct || 
				inner_type->kind & type_kind_union) {
				// add a copy of the members directly to the outer type
				variable_collection* inner_type_cur = inner_type->members;
				variable_collection* inner_member_cur = NULL;
				while (inner_type_cur != NULL) {
					if (inner_members == NULL)
					{
						inner_members = variable_collection_create();
						inner_member_cur = inner_members;
					}
					else {
						inner_member_cur->next = variable_collection_create();
						inner_member_cur = inner_member_cur->next;
					}

					// copy details
					if (variable_collection_copy(inner_type_cur, inner_member_cur) != AST_SUCCESS) {
						return 0;
					}

					// advance
					inner_type_cur = inner_type_cur->next;
				}
			}

			break;

		case partial_declaration_type_function_pointer:
			// function pointer

			// populate the function details
			inner_func = function_def_create();
			function_def_copy_from_partial_declaration(inner_func, &dec);
			inner_func->kind = function_kind_pointer;

			// parse the function declaration
			if (read_function_definition(context, inner_func, token) != 1) {
				printf("err: failed to read function definition\n");
				return 0;
			}

			// ensure we are on the right token
			if (token->token != RIGHT_PARAM) {
				printf("err: expected ')' found '%s'\n", token->text);
				return 0;
			}
			token = tokenizer_next(token);
			if (token->token != SEMICOLON) {
				printf("err: expected ';' found '%s'\n", token->text);
				return 0;
			}

			// register this type
			if (list_add(context->all_functions, inner_func) != 0) {
				function_def_destroy(inner_func);
				return 0;
			}

			// create a variable of this type
			// type_name (the name of the function pointer)
			inner_members = variable_collection_create();
			inner_members->variable->type_name = (char*)malloc(strlen(inner_func->name) + 1);
			if (inner_members->variable->type_name == NULL) return 0;
			strcpy_s(inner_members->variable->type_name, strlen(inner_func->name) + 1, inner_func->name);
			// name
			inner_members->variable->name = (char*)malloc(strlen(inner_func->name) + 1);
			if (inner_members->variable->name == NULL) return 0;
			strcpy_s(inner_members->variable->name, strlen(inner_func->name) + 1, inner_func->name);
			// set that this is a reference
			inner_members->variable->dereference_count = 1;

			// cleanup
			inner_func = NULL;

			break;

		default:
			printf("err: unexpected declaration type\n");
			return 0;
		}

		if (append_type_members(type, &members_tail, inner_members) != 1) {
			return 0;
		}
	}
}

int read_function_definition(semanticizer_context* context, function_def* function, tokenizer_token* token) {
	// read the function declaration
	// eg. int foo(int a, int b) { 
	// prepopulated with type_name="int" and variable_name="foo"
	if (function == NULL || token == NULL) return 0;

	// Some complex declarators (for example functions returning array/function
	// pointers) leave the tokenizer on the trailing return-type suffix or body
	// marker rather than on the function parameter list.
	if (token->token == LEFT_CURLYBRACE ||
		token->token == LEFT_BRACKET ||
		token->token == SEMICOLON ||
		token->token == ASSIGNMENT ||
		token->token == COMMA) {
		function->parameters = NULL;
		return 1;
	}

	// read the parameters
	function->parameters = variable_collection_create();
	if (read_multi_type_variable_list(context, function->parameters, token) != 1) {
		printf("err: failed to read function parameters\n");
		return 0;
	}

	// check if there are any parameters (it not, remove them)
	if ((function->parameters->variable->type_name == NULL ||
		strcmp(function->parameters->variable->type_name, "void") == 0) &&
		function->parameters->variable->dereference_count == 0 &&
		function->parameters->next == NULL) {
		variable_collection_destroy(function->parameters);
		function->parameters = NULL;
	}

	return 1;
}

int read_if_body(semanticizer_context* context, list* basic_blocks, tokenizer_token* token) {
	if (basic_blocks == NULL) {
		return 1;
	}

	// read the if body
	if (token->token == LEFT_CURLYBRACE) {
		// read multiple basic blocks
		if (read_multiple_basic_blocks(context, basic_blocks, token) != 1) {
			printf("err: failed to read if body\n");
			return 0;
		}

		// validate that we are on the ending curly brace
		if (token->token != RIGHT_CURLYBRACE) {
			printf("err: expected '}' found '%s'\n", token->text);
			return 0;
		}

		// get next token
		token = tokenizer_next(token);
	}
	else {
		// read the next basic block
		basic_block* true_block = read_one_basic_block(context, token, 0 /* not top level statement*/);
		if (true_block == NULL) {
			printf("err: failed to read if body\n");
			return 0;
		}
		if (list_add(basic_blocks, true_block) != 0) {
			basic_block_destroy(true_block);
			return 0;
		}
	}

	return 1;
}

basic_block* read_if_statements(semanticizer_context* context, tokenizer_token* token) {
	// read the if statements
	// eg. if (a == 1) { return 1; } else { return 0; }
	basic_block* block = basic_block_create();
	block->kind = basic_block_kind_if;

	// read the if condition
	token = tokenizer_next(token);
	if (token->token != LEFT_PARAM) {
		printf("err: expected '(' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}

	// read the expression
	token = tokenizer_next(token);
	block->if_expression = read_expression_allow_comma(token);
	if (block->if_expression == NULL) {
		printf("err: failed to read expression\n");
		basic_block_destroy(block);
		return NULL;
	}

	// skip trailing param
	if (token->token != RIGHT_PARAM) {
		printf("err: expected ')' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}
	token = tokenizer_next(token);

	// read the if body
	block->if_true_body = list_create(10);
	if (read_if_body(context, block->if_true_body, token) != 1) {
		printf("err: failed to read if body\n");
		basic_block_destroy(block);
		return NULL;
	}

	// look ahead and check if the next token is an else
	if (token->token == KEYWORD_ELSE) {
		// get next token
		token = tokenizer_next(token);

		// check what sort of else statement this is
		if (token->token == KEYWORD_IF) {
			// read the if statement
			basic_block* false_branch = read_if_statements(context, token);
			if (false_branch == NULL) {
				printf("err: failed to read if statement\n");
				basic_block_destroy(block);
				return NULL;
			}
			// set as body
			false_branch->is_else_if = 1;
			block->if_false_body = list_create(1);
			if (list_add(block->if_false_body, false_branch) != 0) {
				basic_block_destroy(false_branch);
				basic_block_destroy(block);
				return NULL;
			}
		}
		else {
			// read the if basic blocks
			block->if_false_body = list_create(10);
			if (read_if_body(context, block->if_false_body, token) != 1) {
				printf("err: failed to read if body\n");
				basic_block_destroy(block);
				return NULL;
			}
		}
	}

	return block;
}

static int append_switch_case_expression(expression_def** head_case_expression, expression_def* case_expression) {
	expression_def* or_expression = NULL;

	if (case_expression == NULL) {
		return 0;
	}

	if (*head_case_expression == NULL) {
		*head_case_expression = case_expression;
		return 1;
	}

	// Consecutive case labels share one body, so OR their equality tests together.
	or_expression = expression_def_create();
	if (or_expression == NULL) {
		return 0;
	}

	or_expression->kind = expression_kind_operator;
	or_expression->operator = (char*)malloc(3);
	if (or_expression->operator == NULL) {
		expression_def_destroy(or_expression);
		return 0;
	}
	strcpy_s(or_expression->operator, 3, "||");
	or_expression->left = *head_case_expression;
	or_expression->right = case_expression;
	*head_case_expression = or_expression;
	return 1;
}

basic_block* read_switch(semanticizer_context* context, tokenizer_token* token) {
	// convert a switch statement into a series of if statements
	// eg. switch (a) { case 1: return 1; case 2: return 2; default: return 0; }

	// todo - the value from the switch statement should be stored in a local variable (but what type?)

	// the outcome will be a basic block if structure
	// block->branch_expression = a == 1
	// block->branch_true = return 1
	// block->branch_false = inner_block1
	//	     inner_block1->branch_expression = a == 2
	//       inner_block1->branch_true = return 2
	//       inner_block1->branch_false = inner_block2
	//           inner_block2->branch_expression = 1 == 1
	//           inner_block2->branch_true = return 0

	expression_def* initial_switch_expression = NULL;

	if (token->token != KEYWORD_SWITCH) {
		printf("err: expected 'switch' found '%s'\n", token->text);
		return NULL;
	}

	// create the switch expression
	initial_switch_expression = expression_def_create();

	// start to read the switch expression
	token = tokenizer_next(token);
	if (token->token != LEFT_PARAM) {
		printf("err: expected '(' found '%s'\n", token->text);
		expression_def_destroy(initial_switch_expression);
		return NULL;
	}

	// read the switch expression
	initial_switch_expression->left = read_expression_allow_comma(token);
	if (initial_switch_expression->left == NULL) {
		printf("err: failed to read expression\n");
		expression_def_destroy(initial_switch_expression);
		return NULL;
	}

	// set the switch expression to equality
	initial_switch_expression->kind = expression_kind_operator;
	initial_switch_expression->operator = (char*)malloc(3);
	if (initial_switch_expression->operator == NULL) return NULL;
	strcpy_s(initial_switch_expression->operator, 3, "==");

	// end of the switch expression
	if (token->token != LEFT_CURLYBRACE) {
		printf("err: expected '{' found '%s'\n", token->text);
		expression_def_destroy(initial_switch_expression);
		return NULL;
	}

	// read the switch body
	token = tokenizer_next(token);
	basic_block* head_block = NULL;
	basic_block* tail_block = NULL;
	expression_def* head_case_expression = NULL;
	while (1) {
		switch (token->token) {
		case RIGHT_CURLYBRACE:
			// end of switch
			if (head_block == NULL) {
				head_block = basic_block_create();
				if (head_block == NULL) {
					expression_def_destroy(initial_switch_expression);
					return NULL;
				}
				head_block->kind = basic_block_kind_none;
			}

			// read next token
			token = tokenizer_next(token);
			expression_def_destroy(initial_switch_expression);
			return head_block;

		case KEYWORD_DEFAULT:
		case KEYWORD_CASE:
			// stitch into the overall switch block
			if (head_block == NULL) {
				head_block = basic_block_create();
				head_block->kind = basic_block_kind_if;
				head_block->is_switch = 1;
				tail_block = head_block;
			}
			else {
				// add an else block
				tail_block->if_false_body = list_create(1);
				basic_block* else_block = basic_block_create();
				else_block->kind = basic_block_kind_if;
				else_block->is_else_if = 1;
				if (list_add(tail_block->if_false_body, else_block) != 0) {
					basic_block_destroy(else_block);
					return NULL;
				}
				tail_block = else_block;
			}

			// read ahead to get the case constant (repeat if multiples)
			while (1) {
				if (token->token != KEYWORD_CASE) {
					// got the set of case statements
					break;
				}

				// get the case expression
				token = tokenizer_next(token);
				// Copy the original switch expression for each case equality.
				expression_def* case_expression = expression_def_copy(initial_switch_expression);
				if (case_expression == NULL) {
					return NULL;
				}

				case_expression->right = read_expression(token);
				if (case_expression->right == NULL) {
					expression_def_destroy(case_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}

				if (append_switch_case_expression(&head_case_expression, case_expression) != 1) {
					expression_def_destroy(case_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}

				// make sure we are at the right token
				if (token->token != COLON) {
					printf("err: expected ':' found '%s'\n", token->text);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}

				// read again
				token = tokenizer_next(token);
			}

			// check if this is the default case
			if (token->token == KEYWORD_DEFAULT) {
				expression_def* default_expression = expression_def_create();
				if (default_expression == NULL) {
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}

				// create an expression that is always true (1==1)
				default_expression->kind = expression_kind_operator;

				// operator
				default_expression->operator = (char*)malloc(3);
				if (default_expression->operator == NULL) {
					expression_def_destroy(default_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
				strcpy_s(default_expression->operator, 3, "==");
				// left
				default_expression->left = expression_def_create();
				if (default_expression->left == NULL) {
					expression_def_destroy(default_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
				default_expression->left->kind = expression_kind_constant_number;
				default_expression->left->operand = (char*)malloc(2);
				if (default_expression->left->operand == NULL) {
					expression_def_destroy(default_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
				strcpy_s(default_expression->left->operand, 2, "1");
				// right
				default_expression->right = expression_def_create();
				if (default_expression->right == NULL) {
					expression_def_destroy(default_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
				default_expression->right->kind = expression_kind_constant_number;
				default_expression->right->operand = (char*)malloc(2);
				if (default_expression->right->operand == NULL) {
					expression_def_destroy(default_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
				strcpy_s(default_expression->right->operand, 2, "1");

				if (append_switch_case_expression(&head_case_expression, default_expression) != 1) {
					expression_def_destroy(default_expression);
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}

				// read next token
				token = tokenizer_next(token);
				if (token == NULL || token->token != COLON) {
					printf("err: expected ':' found '%s'\n", token ? token->text : "NULL");
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
				token =	tokenizer_next(token);
				if (token == NULL) {
					expression_def_destroy(head_case_expression);
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
			}

			// validate that we have an expression
			if (head_case_expression == NULL) {
				printf("err: failed to read case expression\n");
				expression_def_destroy(initial_switch_expression);
				basic_block_destroy(head_block);
				return NULL;
			}

			// connect the expression with the current if block
			tail_block->if_expression = head_case_expression;
			head_case_expression = NULL;

			// read the case body
			while (token->token == PRE_PROCESSOR) {
				token = tokenizer_next(token);
				if (token == NULL) {
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
			}

			if (token->token == SEMICOLON) {
				// read next token
				token = tokenizer_next(token);
			}
			else if (token->token == KEYWORD_CASE ||
				token->token == KEYWORD_DEFAULT ||
				token->token == RIGHT_CURLYBRACE) {
				// empty fallthrough body
			}
			else {
				tail_block->if_true_body = list_create(10);
				if (read_switch_case_blocks(context, tail_block->if_true_body, token) != 1) {
					printf("err: failed to read case body\n");
					expression_def_destroy(initial_switch_expression);
					basic_block_destroy(head_block);
					return NULL;
				}
			}

			break;

		default:
			printf("err: unknown token '%s'\n", token->text);
			expression_def_destroy(initial_switch_expression);
			basic_block_destroy(head_block);
			return NULL;
		}
	}
}

basic_block* read_while(semanticizer_context* context, tokenizer_token* token) {
	// read the while statement
	// eg. while (a == 1) { return 1; }
	if (token->token != KEYWORD_WHILE) {
		printf("err: expected 'while' found '%s'\n", token->text);
		return NULL;
	}

	basic_block* block = basic_block_create();
	block->kind = basic_block_kind_while;

	// read the while condition
	token = tokenizer_next(token);
	if (token->token != LEFT_PARAM) {
		printf("err: expected '(' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}

	// read the expression
	token = tokenizer_next(token);
	block->loop_expression = read_expression_allow_comma(token);
	if (block->loop_expression == NULL) {
		printf("err: failed to read expression\n");
		basic_block_destroy(block);
		return NULL;
	}

	// skip trailing param
	if (token->token != RIGHT_PARAM) {
		printf("err: expected ')' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}
	token = tokenizer_next(token);

	// read the while body
	if (token->token == LEFT_CURLYBRACE) {
		// read until the end of the while body
		block->loop_body = list_create(10);
		if (read_multiple_basic_blocks(context, block->loop_body, token) != 1) {
			printf("err: failed to read while body\n");
			basic_block_destroy(block);
			return NULL;
		}

		// verify that we are at the end
		if (token->token != RIGHT_CURLYBRACE) {
			printf("err: expected '}' found '%s'\n", token->text);
			basic_block_destroy(block);
			return NULL;
		}
		token = tokenizer_next(token);
	}
	else {
		// read one basic block
		block->loop_body = list_create(1);
		basic_block* loop_block = read_one_basic_block(context, token, 0 /* not top level statement*/);
		if (loop_block == NULL) {
			printf("err: failed to read while body\n");
			basic_block_destroy(block);
			return NULL;
		}
		if (list_add(block->loop_body, loop_block) != 0) {
			basic_block_destroy(loop_block);
			basic_block_destroy(block);
			return NULL;
		}
	}

	return block;
}

basic_block* read_do_while(semanticizer_context* context, tokenizer_token* token) {
	// read the do while statement
	// eg. do { return 1; } while (a == 1);
	if (token->token != KEYWORD_DO) {
		printf("err: expected 'do' found '%s'\n", token->text);
		return NULL;
	}
	token = tokenizer_next(token);

	basic_block* block = basic_block_create();
	block->kind = basic_block_kind_do_while;

	// read the do while body
	block->loop_body = list_create(10);
	if (read_multiple_basic_blocks(context, block->loop_body, token) != 1) {
		printf("err: failed to read do while body\n");
		basic_block_destroy(block);
		return NULL;
	}

	// verify that we are at the end
	if (token->token != RIGHT_CURLYBRACE) {
		printf("err: expected '}' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}
	token = tokenizer_next(token);
	if (token->token != KEYWORD_WHILE) {
		printf("err: expected 'while' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}

	// read the while condition
	token = tokenizer_next(token);
	if (token->token != LEFT_PARAM) {
		printf("err: expected '(' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}

	// read the expression
	token = tokenizer_next(token);
	block->loop_expression = read_expression_allow_comma(token);
	if (block->loop_expression == NULL) {
		printf("err: failed to read expression\n");
		basic_block_destroy(block);
		return NULL;
	}

	// skip trailing param
	if (token->token != RIGHT_PARAM) {
		printf("err: expected ')' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}
	token = tokenizer_next(token);

	// verify that we are at the end
	if (token->token != SEMICOLON) {
		printf("err: expected ';' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}
	token = tokenizer_next(token);

	return block;
}

basic_block* read_for(semanticizer_context* context, tokenizer_token* token) {
	// read the for statement
	// eg. for (int i = 0; i < 10; i++) { return 1; }
	if (token->token != KEYWORD_FOR) {
		printf("err: expected 'for' found '%s'\n", token->text);
		return NULL;
	}
	token = tokenizer_next(token);

	char loop_inc_label[MAX_FULL_NAME_LENGTH];
	basic_block* block = basic_block_create();
	block->kind = basic_block_kind_for;

	// read the for condition
	if (token->token != LEFT_PARAM) {
		printf("err: expected '(' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}

	// read the for initialization
	token = tokenizer_next(token);
	if (token->token == SEMICOLON) {
		// no initialization
	}
	else {
		// read the initialization as part of the basic block
		partial_declaration dec;
		partial_declaration_initialize(&dec);
		partial_declaration_type dec_type = partial_declaration_parse(&dec, token);

		if (dec_type != partial_declaration_type_variable &&
			dec_type != partial_declaration_type_expression) {
			printf("err: expected variable/expression declaration\n");
			basic_block_destroy(block);
			return NULL;
		}

		block->loop_initialization = variable_collection_create();
		if (block->loop_initialization == NULL) {
			basic_block_destroy(block);
			return NULL;
		}

		if (dec_type == partial_declaration_type_variable) {
			variable_collection_copy_from_partial_declaration(block->loop_initialization, &dec);
			if (read_single_type_variable_list(block->loop_initialization, token) != 1) {
				printf("err: failed to read initialization\n");
				basic_block_destroy(block);
				return NULL;
			}
		}
		else {
			block->loop_initialization->variable->initialization_expression = expression_def_create();
			if (block->loop_initialization->variable->initialization_expression == NULL) {
				printf("err: failed to allocate initialization expression\n");
				basic_block_destroy(block);
				return NULL;
			}
			expression_def_copy_from_partial_declaration(block->loop_initialization->variable->initialization_expression, &dec);
			block->loop_initialization->variable->initialization_expression = read_basic_block_expression(
				context,
				block->loop_initialization->variable->initialization_expression,
				token);
			if (block->loop_initialization->variable->initialization_expression == NULL) {
				printf("err: failed to read initialization expression\n");
				basic_block_destroy(block);
				return NULL;
			}
		}
	}

	// read the for condition
	token = tokenizer_next(token);
	if (token->token == SEMICOLON) {
		// no condition
	}
	else {
		// read the expression
		block->loop_expression = read_expression_allow_comma(token);
		if (block->loop_expression == NULL) {
			printf("err: failed to read expression\n");
			basic_block_destroy(block);
			return NULL;
		}
	}

	// read the for increment
	if (token->token != SEMICOLON) {
		printf("err: expected ';' found '%s'\n", token->text);
		basic_block_destroy(block);
		return NULL;
	}

	// read the for increment
	token = tokenizer_next(token);
	// list of basic_blocks
	list* advance_blocks = NULL; 
	if (token->token == RIGHT_PARAM) {
		// no increment
		token = tokenizer_next(token);
	}
	else {
		// read the increment - add to the end of the basic block for the for loop (eg. increment as the last thing done)
		advance_blocks = list_create(2);
		while (1) {
			// get the next basic block
			basic_block* inc_block = basic_block_create();
			inc_block->kind = basic_block_kind_expression;
			inc_block->expression = read_expression(token);
			if (inc_block->expression == NULL) {
				printf("err: failed to read increment\n");
				basic_block_destroy(block);
				basic_block_destroy(inc_block);
				if (advance_blocks != NULL) {
					for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
					list_destroy(advance_blocks);
				}
				return NULL;
			}
			if (list_add(advance_blocks, inc_block) != 0) {
				basic_block_destroy(inc_block);
				basic_block_destroy(block);
				if (advance_blocks != NULL) {
					for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
					list_destroy(advance_blocks);
				}
				return NULL;
			}

			// check the token
			if (token->token == COMMA) {
				// read the next increment
				token = tokenizer_next(token);
			}
			else if (token->token == RIGHT_PARAM) {
				// read next token
				token = tokenizer_next(token);
				// end of the list
				break;
			}
			else {
				printf("err: unknown token '%s'\n", token->text);
				basic_block_destroy(block);
				if (advance_blocks != NULL) {
					for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
					list_destroy(advance_blocks);
				}
				return NULL;
			}
		}
	}

	// read the for body
	if (token->token == LEFT_CURLYBRACE) {
		block->loop_body = list_create(10);
		if (read_multiple_basic_blocks(context, block->loop_body, token) != 1) {
			printf("err: failed to read multiple basic blocks\n");
			basic_block_destroy(block);
			if (advance_blocks != NULL) {
				for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
				list_destroy(advance_blocks);
			}
			return NULL;
		}

		// verify that we are at the end
		if (token->token != RIGHT_CURLYBRACE) {
			printf("err: expected '}' found '%s'\n", token->text);
			basic_block_destroy(block);
			if (advance_blocks != NULL) {
				for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
				list_destroy(advance_blocks);
			}
			return NULL;
		}
		token = tokenizer_next(token);
	}
	else {
		// read a single basic block
		block->loop_body = list_create(1);
		basic_block* body = read_one_basic_block(context, token, 0 /* top_level_statement*/);
		if (body == NULL) {
			printf("err: failed to read the body expression\n");
			basic_block_destroy(block);
			if (advance_blocks != NULL) {
				for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
				list_destroy(advance_blocks);
			}
			return NULL;
		}
		if (list_add(block->loop_body, body) != 0) {
			basic_block_destroy(body);
			basic_block_destroy(block);
			if (advance_blocks != NULL) {
				for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
				list_destroy(advance_blocks);
			}
			return NULL;
		}
	}

	// loop through the body and replace any continue statements with a goto to the increment
	// other loop types do not need this because continue semantics work correctly (eg. goto start of the loop)
	//  whereas for does not work, as the increment is at the end of the loop
	// This keeps `continue` in for-loops aligned with C semantics after lowering.
	sprintf_s(loop_inc_label, MAX_FULL_NAME_LENGTH, "for_inc_%d", next_int32());
	for (int i = 0; i < block->loop_body->length; i++) {
		basic_block* cur = (basic_block*)list_get(block->loop_body, i);
		if (cur->kind == basic_block_kind_continue) {
			// replace with a goto
			cur->kind = basic_block_kind_goto_source;
			cur->goto_label = (char*)malloc(strlen(loop_inc_label)+1);
			if (cur->goto_label == NULL) return NULL;
			strcpy_s(cur->goto_label, strlen(loop_inc_label) + 1, loop_inc_label);
		}
	}

	// add a label to indicate that this is the loop increment
	basic_block* inc_label = basic_block_create();
	inc_label->kind = basic_block_kind_goto_destination;
	inc_label->goto_label = (char*)malloc(strlen(loop_inc_label) + 1);
	if (inc_label->goto_label == NULL) return NULL;
	strcpy_s(inc_label->goto_label, strlen(loop_inc_label) + 1, loop_inc_label);
	if (list_add(block->loop_body, inc_label) != 0) {
		basic_block_destroy(inc_label);
		basic_block_destroy(block);
		if (advance_blocks != NULL) {
			for (int i = 0; i < advance_blocks->length; i++) basic_block_destroy((basic_block*)list_get(advance_blocks, i));
			list_destroy(advance_blocks);
		}
		return NULL;
	}
	
	// add the loop advancement statements
	if (advance_blocks != NULL) {	
		for (int i = 0; i < advance_blocks->length; i++) {
			if (list_add(block->loop_body, list_get(advance_blocks, i)) != 0) {
				basic_block_destroy(block);
				for (int j = i; j < advance_blocks->length; j++) basic_block_destroy((basic_block*)list_get(advance_blocks, j));
				list_destroy(advance_blocks);
				return NULL;
			}
		}
		// free the list
		list_destroy(advance_blocks);
	}

	return block;
}

basic_block* read_one_basic_block(semanticizer_context* context, tokenizer_token* token, int top_level_statement) {
	basic_block* block = NULL;
	partial_declaration dec;
	while (1) {
		// pre-filtering
		switch (token->token) {
		case END_OF_FILE:
		case RIGHT_CURLYBRACE:
			// end of function
			basic_block_destroy(block);
			return NULL;

		case PRE_PROCESSOR:
			// exclude the following preprocessor directives
			if (strncmp(token->text, "#include", 8) == 0 ||
				strncmp(token->text, "#error", 6) == 0 ||
				strncmp(token->text, "#pragma", 7) == 0 ||
				strncmp(token->text, "#line", 5) == 0 ||
				strncmp(token->text, "#warning", 8) == 0) {

				// handle #pragma once
				if (strncmp(token->text, "#pragma", 7) == 0 &&
					strstr(token->text, "once") != NULL) {
					semanticizer_mark_pragma_once(context, token->file_name);
				}

				if (top_level_statement != 0 && strncmp(token->text, "#include", 8) == 0) {
					tokenizer_token* include_token = preprocessor_open_include(token);
					if (include_token != NULL) {
						if (semanticizer_is_pragma_once(context, include_token->file_name)) {
							// already included via #pragma once — skip but still import defines
							import_include_defines(token, include_token);
							tokenizer_close(include_token);
						}
						else {
							if (semanticizer_parse(context, include_token) == NULL) {
								tokenizer_close(include_token);
								basic_block_destroy(block);
								return NULL;
							}
							import_include_defines(token, include_token);
							tokenizer_close(include_token);
						}
					}
				}

				// ignore
				token = tokenizer_next(token);
			}
			else {
				printf("err: unexpected preprocessor directive '%s'\n", token->text);
				basic_block_destroy(block);
				return NULL;
			}
			continue;

		default:

			// check for static_assert (only relevant for IDENTIFIER tokens)
			if (token->token == IDENTIFIER && is_static_assert_token(token) != 0) {
				if (read_static_assert_statement(token) != 1) {
					printf("err: failed to read static assert\n");
					basic_block_destroy(block);
					return NULL;
				}
				token = tokenizer_next(token);
				continue;
			}

			// read ahead to determine what happens next in the method
			partial_declaration_initialize(&dec);
			partial_declaration_type dec_type = partial_declaration_parse(&dec, token);

			// adjust declaration of a function def to an expression if not a top level statement
			if (dec_type == partial_declaration_type_function_or_pointer && top_level_statement == 0) {
				dec_type = partial_declaration_type_expression;
			}

			// read the next part of this basic block
			switch (dec_type) {
			case partial_declaration_type_invalid:
				printf("err: failed to parse the declaration\n");
				basic_block_destroy(block);
				return NULL;

			case partial_declaration_type_variable:
				// create the block and add the variable
				block = basic_block_create();
				block->kind = basic_block_kind_variable;
				block->variable = variable_collection_create();
				variable_collection_copy_from_partial_declaration(block->variable, &dec);

				// read the variable and initialization
				if (read_single_type_variable_list(block->variable, token) != 1) {
					printf("err: failed to read variable\n");
					basic_block_destroy(block);
					return NULL;
				}

				// advance token
				if (read_past_semicolon(token) != 1) {
					basic_block_destroy(block);
					return NULL;
				}

				return block;

			case partial_declaration_type_expression:
				// this is an expression
				//  1) function call with a void return (eg. printf("%s", str);)
				//  2) assignment (eg. a = 1;) (eg. a->b = 1;) (eg. a[0] = ...)
				block = basic_block_create();
				block->kind = basic_block_kind_expression;

				// copy the partial declaration into the expression
				block->expression = expression_def_create();
				expression_def_copy_from_partial_declaration(block->expression, &dec);

				// read the expression
				block->expression = read_basic_block_expression(context, block->expression, token);
				// avoid empty methods (eg. ;)
				if (block->expression == NULL && token->token != SEMICOLON) {
					printf("err: failed to read expression\n");
					basic_block_destroy(block);
					return NULL;
				}

				// advance token
				if (read_past_semicolon(token) != 1) {
					basic_block_destroy(block);
					return NULL;
				}

				return block;

			case partial_declaration_type_type:
				// local type declaration
				block = basic_block_create();
				block->kind = basic_block_kind_type;
				block->type = type_def_create();
				type_def_copy_from_partial_declaration(block->type, &dec);

				if (dec.has_enum != 0) {
					if (read_enum_definition(context, block->type, token) != 1) {
						printf("err: failed to read enum definition\n");
						basic_block_destroy(block);
						return NULL;
					}
				}
				else if (dec.has_struct != 0 || dec.has_union != 0) {
					if (read_struct_or_union_definition(context, block->type, token) != 1) {
						printf("err: failed to read type definition\n");
						basic_block_destroy(block);
						return NULL;
					}
				}
				else {
					printf("err: unexpected type\n");
					basic_block_destroy(block);
					return NULL;
				}

				// transform the type into a variable when not top level
				if (top_level_statement == 0) {
					if (block->type->kind & type_kind_enum ||
						block->type->names == NULL) {
						// this type is stored in the context as a global type
						// enums should not be added to the list of basic blocks
						// even if it has a name
						// types without names should also not be stored in the list of basic blocks
						block->kind = basic_block_kind_none;
						block->type = NULL; // not leaking as this type is stored in the context
					}
					else {
						// this basic block should be converted into a variable(s) of this type
						block->variable = variable_collection_create();
						variable_collection_copy_from_type(block->variable, block->type);
						// set this to a variable
						block->kind = basic_block_kind_variable;
						block->type = NULL; // this is not leaking as the type is stored in the context
					}
				}

				// advance token
				if (read_past_semicolon(token) != 1) {
					basic_block_destroy(block);
					return NULL;
				}

				return block;

			case partial_declaration_type_function_pointer:
			case partial_declaration_type_function_or_pointer:
				// parse the function parameters to determine if function, function declaration, or function pointer

				// populate the function details
				block = basic_block_create();
				block->kind = basic_block_kind_function;
				block->function = function_def_create();
				function_def_copy_from_partial_declaration(block->function, &dec);

				// parse the function declaration
				if (read_function_definition(context, block->function, token) != 1) {
					printf("err: failed to read function definition\n");
					basic_block_destroy(block);
					return NULL;
				}

				// determine if this is a function start, function definition, or
				// function pointer type (which should be registered). Complex
				// declarators may leave trailing [] or () return-type suffixes.
				if (token->token == RIGHT_PARAM) {
					token = tokenizer_next(token);
				}
				while (token != NULL &&
					(token->token == LEFT_BRACKET || token->token == LEFT_PARAM)) {
					if (token->token == LEFT_BRACKET) {
						if (read_balanced_tokens(token, LEFT_BRACKET, RIGHT_BRACKET) != 1) {
							printf("err: failed to read array declarator\n");
							basic_block_destroy(block);
							return NULL;
						}
					}
					else {
						if (read_balanced_tokens(token, LEFT_PARAM, RIGHT_PARAM) != 1) {
							printf("err: failed to read function declarator\n");
							basic_block_destroy(block);
							return NULL;
						}
					}
					token = tokenizer_next(token);
				}
				if (token == NULL) {
					printf("err: unexpected end of tokens while reading function\n");
					basic_block_destroy(block);
					return NULL;
				}

				switch (token->token) {
				case SEMICOLON:
					// this is a function declaration
					if (dec_type == partial_declaration_type_function_pointer) {
						// this is a function pointer
						block->function->kind = function_kind_pointer;
					}
					else {
						// function declaration
						block->function->kind = function_kind_definition;
					}
					break;

				case LEFT_CURLYBRACE:
					// this is a function body
					block->function->kind = function_kind_with_body;
					block->function->basic_blocks = list_create(10);
					if (read_multiple_basic_blocks(context, block->function->basic_blocks, token) != 1) {
						printf("err: failed to read function body\n");
						basic_block_destroy(block);
						return NULL;
					}
					break;

				default:
					printf("err: unexpected token '%s'\n", token->text);
					basic_block_destroy(block);
					return NULL;
				}

				// read next token
				token = tokenizer_next(token);

				return block;

			case partial_declaration_type_if:
				// read the if statements
				block = read_if_statements(context, token);
				if (block == NULL) {
					printf("err: failed to read if statement\n");
					return NULL;
				}

				return block;

			case partial_declaration_type_do:
				// read do while
				block = read_do_while(context, token);
				if (block == NULL) {
					printf("err: failed to read do while statement\n");
					return NULL;
				}
				return block;

			case partial_declaration_type_while:
				// read while statement
				block = read_while(context, token);
				if (block == NULL) {
					printf("err: failed to read while statement\n");
					return NULL;
				}
				return block;

			case partial_declaration_type_for:
				// read the for statement
				block = read_for(context, token);
				if (block == NULL) {
					printf("err: failed to read for statement\n");
					return NULL;
				}
				return block;

			case partial_declaration_type_switch:
				// todo - switch expressions may have side effects - currently are called for every case (eg. switch(Function2()) ...)

				// read switch statement (convert to if statements)
				block = read_switch(context, token);
				return block;

			case partial_declaration_type_break:
				// create the break block
				block = basic_block_create();
				block->kind = basic_block_kind_break;

				// read next token
				token = tokenizer_next(token);

				// advance token
				if (read_past_semicolon(token) != 1) {
					basic_block_destroy(block);
					return NULL;
				}

				return block;

			case partial_declaration_type_continue:
				// return the continue block
				block = basic_block_create();
				block->kind = basic_block_kind_continue;

				// read next token
				token = tokenizer_next(token);

				// advance token
				if (read_past_semicolon(token) != 1) {
					basic_block_destroy(block);
					return NULL;
				}

				return block;

			case partial_declaration_type_return:
				// read past the return
				token = tokenizer_next(token);

				// create a return block
				block = basic_block_create();
				block->kind = basic_block_kind_return;

				// parse the expression
				if (token->token != SEMICOLON) {
					block->expression = read_expression_allow_comma(token);
				}

				// advance token
				if (read_past_semicolon(token) != 1) {
					basic_block_destroy(block);
					return NULL;
				}

				return block;

			case partial_declaration_type_label:
				// this is the goto destination
				block = basic_block_create();
				block->kind = basic_block_kind_goto_destination;

				// copy the label
				block->goto_label = (char*)malloc(strlen(dec.variable_name) + 1);
				if (block->goto_label == NULL) return 0;
				strcpy_s(block->goto_label, strlen(dec.variable_name) + 1, dec.variable_name);

				// advance token
				if (token->token != COLON) {
					printf("err: expected ':' found '%s'\n", token->text);
					basic_block_destroy(block);
					return NULL;
				}
				token = tokenizer_next(token);

				return block;

			case partial_declaration_type_goto:
				// this is the goto source
				block = basic_block_create();
				block->kind = basic_block_kind_goto_source;

				// read next token
				token = tokenizer_next(token);
				if (token->token != IDENTIFIER) {
					printf("err: expected identifier found '%s'\n", token->text);
					basic_block_destroy(block);
					return NULL;
				}

				// copy the label
				block->goto_label = (char*)malloc(strlen(token->text) + 1);
				if (block->goto_label == NULL) return 0;
				strcpy_s(block->goto_label, strlen(token->text) + 1, token->text);

				// advance token
				token = tokenizer_next(token);
				if (read_past_semicolon(token) != 1) {
					basic_block_destroy(block);
					return NULL;
				}

				return block;

			default:
				printf("err: unexpected declaration type\n");
				basic_block_destroy(block);
				return NULL;
			}
		}

		// get the next token
		token = tokenizer_next(token);
	}
}

// read switch case body blocks without stripping a leading {
// unlike read_multiple_basic_blocks, treats { as a scope block, not as an outer wrapper
static int read_switch_case_blocks(semanticizer_context* context, list* basic_blocks, tokenizer_token* token) {
	if (basic_blocks == NULL) return 0;

	int curlybrace_count = 0;
	while (1) {
		if (token->token == RIGHT_CURLYBRACE) {
			if (curlybrace_count == 0) {
				return 1;
			}
			curlybrace_count--;

			basic_block* scope_block = basic_block_create();
			scope_block->kind = basic_block_kind_scopechange;
			scope_block->scope_level = curlybrace_count;
			if (list_add(basic_blocks, scope_block) != 0) {
				basic_block_destroy(scope_block);
				return 0;
			}

			token = tokenizer_next(token);
			continue;
		}
		else if (token->token == LEFT_CURLYBRACE) {
			curlybrace_count++;

			basic_block* scope_block = basic_block_create();
			scope_block->kind = basic_block_kind_scopechange;
			scope_block->scope_level = curlybrace_count;
			if (list_add(basic_blocks, scope_block) != 0) {
				basic_block_destroy(scope_block);
				return 0;
			}

			token = tokenizer_next(token);
			continue;
		}

		if (curlybrace_count == 0 &&
			(token->token == KEYWORD_CASE || token->token == KEYWORD_DEFAULT)) {
			return 1;
		}

		basic_block* block = read_one_basic_block(context, token, 0);
		if (block == NULL) {
			if (token->token != RIGHT_CURLYBRACE) {
				printf("err: failed to read basic block\n");
				return 0;
			}
		}
		if (block != NULL) {
			if (block->kind == basic_block_kind_none) {
				basic_block_destroy(block);
			}
			else {
				if (list_add(basic_blocks, block) != 0) {
					basic_block_destroy(block);
					return 0;
				}
			}
		}
	}

	return 0;
}

int read_multiple_basic_blocks(semanticizer_context* context, list* basic_blocks, tokenizer_token* token) {
	// read the function body
	// eg. int foo(int a, int b) { return a + b; }
	// prepopulated with type_name="int" and variable_name="foo"
	if (basic_blocks == NULL) return 0;

	if (token->token == LEFT_CURLYBRACE) {
		// read next token
		token = tokenizer_next(token);
	}

	// read a series of basic blocks
	int curlybrace_count = 0;
	while (1) {
		// track scope of this series of blocks
		if (token->token == RIGHT_CURLYBRACE) {
			if (curlybrace_count == 0) {
				// end of function
				return 1;
			}
			curlybrace_count--;

			// add a scope decrease block
			basic_block* scope_block = basic_block_create();
			scope_block->kind = basic_block_kind_scopechange;
			scope_block->scope_level = curlybrace_count;
			if (list_add(basic_blocks, scope_block) != 0) {
				basic_block_destroy(scope_block);
				return 0;
			}

			// read next token
			token = tokenizer_next(token);
			continue;
		}
		else if (token->token == LEFT_CURLYBRACE) {
			curlybrace_count++;

			// add a scope increase block
			basic_block* scope_block = basic_block_create();
			scope_block->kind = basic_block_kind_scopechange;
			scope_block->scope_level = curlybrace_count;
			if (list_add(basic_blocks, scope_block) != 0) {
				basic_block_destroy(scope_block);
				return 0;
			}

			// read next token
			token = tokenizer_next(token);
			continue;
		}

		if (token->token == KEYWORD_CASE || token->token == KEYWORD_DEFAULT) {
			// end of switch body
			return 1;
		}

		// Scope-change pseudo blocks let emitters recreate local scopes after parsing.
		// get the next basic block
		basic_block* block = read_one_basic_block(context, token, 0 /*not top level statement*/);
		if (block == NULL) {
			if (token->token != RIGHT_CURLYBRACE) {
				printf("err: failed to read basic block\n");
				return 0;
			}
		}
		if (block != NULL) {
			// check if this should not be included in the basic blocks
			if (block->kind == basic_block_kind_none) {
				basic_block_destroy(block);
			}
			else {
				if (list_add(basic_blocks, block) != 0) {
					basic_block_destroy(block);
					return 0;
				}
			}
		}
	}

	return 0;
}

//
// public functions
//

semanticizer_context* semanticizer_parse(semanticizer_context* context, tokenizer_token* token) {
	// read a token at a time and produce semantic meaning
	if (token == NULL) {
		printf("err: invalid token\n");
		return NULL;
	}

	if (context == NULL) {
		// create a new context
		context = semanticizer_create();
	}

	// get the first token, if necessary
	if (token->token == START_OF_FILE) {
		token = tokenizer_next(token);
	}

	// iterate through all the tokens
	while (1) {
		if (token->token == INVALID || token->token == END_OF_FILE) {
			// done parsing
			break;
		}

		// read in the basic block
		long current_position = tokenizer_get_position(token);
		basic_block* block = read_one_basic_block(context, token, 1 /*top level statement*/);

		if (block == NULL) {
			if (token->token == END_OF_FILE) {
				// done parsing
				break;
			}

			printf("err: failed to parse the basic block\n");

			// Recover by preserving skipped source as a comment block so emission can continue.
			// the block failed to parse.  this is either an expression, typedef, or function
			// read until hitting:
			//  ; - this removes the problematic tokens
			//  { - read until a matching }, this removes the problematic tokens
			if (tokenizer_set_position(token, current_position) != 0) {
				printf("err: failed to set tokenizer position\n");
				return context;
			}
			// get the first token (at the new position) (skip preprocessor)
			do {
				token = tokenizer_next(token);
			} while (token->token == PRE_PROCESSOR);

			// create a new block for the comment
			block = basic_block_create();
			block->kind = basic_block_kind_comment;
			read_until_next_basic_block(token, &block->comment, SEMICOLON, LEFT_CURLYBRACE);

			// continue reading
			switch (token->token) {
				case SEMICOLON:
					// this was an expression/definition
					// read past the semicolon
					token = tokenizer_next(token);
					break;
				case LEFT_CURLYBRACE:
					// this was a method
					// read until the end of the method
					read_until_end_of_method(token);
					// check that we are at the end of the method
					if (token->token == END_OF_FILE) {
						// done
					}
					else if (token->token != RIGHT_CURLYBRACE) {
						printf("err: expected '}' found '%s'\n", token->text);
						basic_block_destroy(block);
						return context;
					}
					else {
						// read next token
						token = tokenizer_next(token);
					}
					break;
				case END_OF_FILE:
					break;
				default:
					printf("err: unexpected token '%s'\n", token->text);
					basic_block_destroy(block);
					return context;
			}
		}

		// if this is a variable, display and add to context
		if (block->variable != NULL) {
			variable_collection* cur = block->variable;
#ifdef _DEBUG
			// debug display
			while (cur != NULL) {
				if (cur->variable != NULL) {
					printf("//debug variable: '%s' '%s' = '%s'\n",
						cur->variable->type_name,
						cur->variable->name,
						cur->variable->initialization_expression == NULL ? "nothing" :
						 cur->variable->initialization_expression->operand == NULL ? "nothing" : cur->variable->initialization_expression->operand);
				}
				else {
					printf("err: variable is null\n");
				}
				cur = cur->next;
			}
#endif

			// add to context
			cur = block->variable;
			while (cur != NULL) {
				if (list_add(context->all_variables, cur->variable) != 0) {
					variable_def_destroy(cur->variable);
				}
				cur->variable = NULL;
				cur = cur->next;
			}
		}

		// if this is a type, display
		else if (block->type != NULL) {
#ifdef _DEBUG
			// debug - display the type details
			printf("//debug type: '%s'", block->type->full_name);
			variable_collection* cur = block->type->names;
			while (cur != NULL) {
				if (cur->variable != NULL) {
					printf(" '%s'", cur->variable->name);
				}
				else {
					printf("err: variable is null\n");
				}
				cur = cur->next;
			}
			printf("\n");
#endif
			// transfer ownership to context
			block->type = NULL;
		}

		// if this is a function, display
		else if (block->function != NULL) {
#ifdef _DEBUG
			// debug - display the type details
			{
				if (block->function->return_type != NULL && block->function->name != NULL) {
					printf("//debug function: '%s' '%s'", block->function->return_type, block->function->name);
					variable_collection* fcur = block->function->parameters;
					while (fcur != NULL) {
						if (fcur->variable != NULL && fcur->variable->type_name != NULL && fcur->variable->name != NULL)
							printf(" '%s %s'", fcur->variable->type_name, fcur->variable->name);
						else
							printf(" [NULL variable]");
						fcur = fcur->next;
					}
					printf("\n");
				}
				else {
					printf("//debug function: [NULL return_type=%p name=%p]\n",
						(void*)block->function->return_type, (void*)block->function->name);
				}
			}
#endif

			if (list_add(context->all_functions, block->function) != 0) {
				// Failed to add - keep ownership in block for cleanup
				return 0;
			}
			// transfer ownership to context
			block->function = NULL;
		}

		else if (block->kind == basic_block_kind_comment || block->comment != NULL) {
			// this is a comment
			if (block->comment != NULL) printf("//debug comment: '%s'\n", block->comment);
			else printf("//debug comment: null\n");
			// todo - what about release?
		}

		else {
			printf("err: unknown basic block %d\n", block->kind);
		}

		// clean-up this block
		basic_block_destroy(block);
	}

	if (token->token == INVALID) {
		printf("Invalid token: '%s'\n", token->text);
	}

	return context;
}
