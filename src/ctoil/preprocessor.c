#include "preprocessor.h"
#include "semanticizer.h"
#include <string.h>
#include "malloc_tracked.h"

#define printf tokenizer_printf

// create and destroy

// The preprocessor is deliberately small: it filters conditional blocks, tracks
// object-like defines, and expands only local quoted includes for parsing.

preprocessor_context* preprocessor_context_create() {
	preprocessor_context* pre_context = (preprocessor_context*)malloc(sizeof(preprocessor_context));
	if (pre_context == NULL) return NULL;
	for(int i=0; i<preprocessor_context_length; i++) pre_context->continuations[i] = preprocessor_state_none;
	pre_context->index = 0;
	pre_context->length = preprocessor_context_length;
	pre_context->defines = list_create(2);
	if (pre_context->defines == NULL) {
		free(pre_context);
		return NULL;
	}
	return pre_context;
}

void preprocessor_context_destroy(preprocessor_context* context) {
	if (context != NULL) {
		if (context->defines != NULL) {
			// destroy the defines
			for (int i = 0; i < context->defines->length; i++) {
				variable_def* define = (variable_def*)list_get(context->defines, i);
				variable_def_destroy(define);
			}
			list_destroy(context->defines);
		}
		free(context);
	}
}

void preprocessor_add_define(tokenizer_token* token, variable_def* define) {
	if (token == NULL || token->preprocessor_context == NULL || define == NULL) {
		return;
	}
	preprocessor_context* preprocessor = (preprocessor_context*)token->preprocessor_context;
	if (preprocessor->defines == NULL) return;
	// Ownership transfers to the context list on success.
	if (list_add(preprocessor->defines, define) != 0) {
		variable_def_destroy(define);
	}
}

tokenizer_token* preprocessor_open_include(tokenizer_token* token) {
	size_t idx = 0;
	size_t end_idx = 0;
	size_t relative_length = 0;
	size_t j = 0;
	char relative_path[1024];
	char full_path[1024];

	if (token == NULL ||
		strncmp(token->text, "#include", 8) != 0) {
		return NULL;
	}

	idx = 8;
	while (token->text[idx] == ' ' || token->text[idx] == '\t') idx++;

	// Only expand local quoted includes here. System includes remain as
	// preprocessor directives and are not inlined into the parser.
	if (token->text[idx] != '"') {
		return NULL;
	}
	idx++;

	end_idx = idx;
	while (token->text[end_idx] != '\0' && token->text[end_idx] != '"') end_idx++;
	if (token->text[end_idx] != '"' || end_idx == idx) {
		return NULL;
	}

	relative_length = end_idx - idx;
	if (relative_length >= sizeof(relative_path)) {
		return NULL;
	}
	for (j = 0; j < relative_length; j++) {
		relative_path[j] = token->text[idx + j];
	}
	relative_path[relative_length] = '\0';

	full_path[0] = '\0';

	if (token->file_name != NULL) {
		const char* last_backslash = strrchr(token->file_name, '\\');
		const char* last_slash = strrchr(token->file_name, '/');
		const char* path_separator = last_backslash;
		if (last_slash != NULL &&
			(path_separator == NULL || last_slash > path_separator)) {
			path_separator = last_slash;
		}

		if (path_separator != NULL) {
			size_t directory_length = (size_t)(path_separator - token->file_name) + 1;
			if (directory_length + relative_length >= sizeof(full_path)) {
				return NULL;
			}
			strncpy_s(full_path, sizeof(full_path), token->file_name, directory_length);
			full_path[directory_length] = '\0';
			strcat_s(full_path, sizeof(full_path), relative_path);
		}
	}

	if (full_path[0] == '\0') {
		strcpy_s(full_path, sizeof(full_path), relative_path);
	}

	return tokenizer_open(full_path);
}

int preprocessor_get_define(tokenizer_token* token, int index, variable_def** pdefine) {
	if (token == NULL || token->preprocessor_context == NULL) {
		return 0;
	}
	preprocessor_context* preprocessor = (preprocessor_context*)token->preprocessor_context;
	if (preprocessor->defines == NULL) return 0;
	if (index < 0 || index >= preprocessor->defines->length) {
		return preprocessor->defines->length;
	}
	*pdefine = (variable_def*)list_get(preprocessor->defines, index);
	return index;
}

// parse

preprocessor_outcome preprocessor_filter(tokenizer_token* token) {
	if (token == NULL) return preprocessor_outcome_error;

	// exclude the following preprocessor directives
	if (strncmp(token->text, "#include", 8) == 0 ||
		strncmp(token->text, "#error", 6) == 0 ||
		strncmp(token->text, "#pragma", 7) == 0 ||
		strncmp(token->text, "#line", 5) == 0 ||
		strncmp(token->text, "#warning", 8) == 0) {
		return preprocessor_outcome_return;
	}

	// get a reference to the state stack and define list
	preprocessor_context* preprocessor = (preprocessor_context*)token->preprocessor_context;

	// parse the preprocessor directive into the #<type> <name> <value>
	// use pointer + length to avoid copying and avoid modifying token->text
	char* name_ptr = NULL;
	size_t name_len = 0;
	char* value_ptr = NULL;
	size_t value_len = 0;

	char* name_start = strstr(token->text, " ");
	if (name_start == NULL) name_start = strstr(token->text, "\t");
	if (name_start != NULL) {
		// skip the space
		name_start++;
		if (strncmp(name_start, "not ", 4) == 0) {
			// skip the "not", which is not part of the name
			name_start += 4;
		}
		// find the value
		char* value_start = strstr(name_start, " ");
		if (value_start != NULL) {
			// name is from name_start to value_start
			name_ptr = name_start;
			name_len = value_start - name_start;
			// value is after the space
			value_ptr = value_start + 1;
			value_len = strlen(value_ptr);
		}
		else {
			// no value, just name
			name_ptr = name_start;
			name_len = strlen(name_start);
		}
	}

	// search for the define in the global list
	variable_def* define = NULL;
	int index = 0;
	if (name_ptr != NULL && name_len > 0) {
		for (; index < preprocessor->defines->length; index++) {
			variable_def* cur = (variable_def*)list_get(preprocessor->defines, index);
			// only consider defines
			if ((cur->kind == variable_kind_define) == 0 || (cur->name == NULL)) continue;
			if (strlen(cur->name) == name_len && strncmp(cur->name, name_ptr, name_len) == 0) {
				define = cur;
				break;
			}
		}
	}

	// define set and unset
	if (strncmp(token->text, "#define", 7) == 0) {
		// add or update the value
		if (define == NULL) {
			// create it and add it
			define = variable_def_create();
			if (define == NULL) return preprocessor_outcome_error;
			define->kind = variable_kind_define;
			if (name_ptr != NULL && name_len > 0) {
				define->name = (char*)malloc(name_len + 1);
				if (define->name == NULL) {
					variable_def_destroy(define);
					return preprocessor_outcome_error;
				}
				strncpy_s(define->name, name_len + 1, name_ptr, name_len);
			}
			if (list_add(preprocessor->defines, define) != 0) {
				variable_def_destroy(define);
				return preprocessor_outcome_error;
			}
		}
		else {
			// remove the old value to update it
			expression_def_destroy(define->initialization_expression);
			define->initialization_expression = NULL;
		}

		// add the value
		// Note: after list_add succeeds, define is owned by the list.
		// On failure here, we leave the define in the list (valid but without value).
		if (value_ptr != NULL && value_len > 0) {
			define->initialization_expression = expression_def_create();
			if (define->initialization_expression == NULL) {
				return preprocessor_outcome_error;
			}
			define->initialization_expression->kind = expression_kind_constant;
			define->initialization_expression->operand = (char*)malloc(value_len + 1);
			if (define->initialization_expression->operand == NULL) {
				expression_def_destroy(define->initialization_expression);
				define->initialization_expression = NULL;
				return preprocessor_outcome_error;
			}
			strncpy_s(define->initialization_expression->operand, value_len + 1, value_ptr, value_len);
		}

		// success
		return preprocessor_outcome_goto_next;
	}
	else if (strncmp(token->text, "#undef", 6) == 0) {
		// remove the value
		if (define != NULL && index >= 0 && index < preprocessor->defines->length) {
			list_remove(preprocessor->defines, index);
			variable_def_destroy(define);
		}

		// success
		return preprocessor_outcome_goto_next;
	}

	// check if we need to skip the current set of blocks
	int skip_current_block_count = 0;

	// conditional code inclusion
	if (strstr(token->text, " not ") != NULL ||
		strstr(token->text, "defined(") != NULL) {
		// todo this will not do expression evaluation (eg. #if 1+1) or #if not A or #if defined(A)
		skip_current_block_count = 1;
	}
	else if (strncmp(token->text, "#ifndef", 7) == 0 ||
		strncmp(token->text, "#elnif", 6) == 0) {
		if (define != NULL) {
			// this is defined so exclude until next #<if/elif>
			skip_current_block_count = 1;
		}
	}
	else if (strncmp(token->text, "#ifdef", 6) == 0 ||
		strncmp(token->text, "#if", 3) == 0 ||
		strncmp(token->text, "#elif", 5) == 0) {
		if (define == NULL) {
			// this is not defined so exclude until next #<if/elif>
			skip_current_block_count = 1;
		}
	}
	else if (strncmp(token->text, "#else", 5) == 0) {
		// always include if we get here
	}

	else if (strncmp(token->text, "#endif", 6) == 0) {
		// ignore
	}

	// catch all
	else {
		// unknown
		printf("err: unknown preprocessor directive '%s'\n", token->text);
		return preprocessor_outcome_error;
	}

	// check if we need to push a continuation state to the stack or remove one
	if (strncmp(token->text, "#if", 3) == 0) {
		if (preprocessor->index == preprocessor->length - 1) {
			printf("err: preprocessor_context stack overflow\n");
			return preprocessor_outcome_error;
		}
		// add one
		preprocessor->continuations[preprocessor->index] = preprocessor_state_searching_for_start;
		preprocessor->index++;
	}
	else if (strncmp(token->text, "#endif", 6) == 0) {
		if (preprocessor->index == 0) {
			printf("err: preprocessor_context stack underflow\n");
			return preprocessor_outcome_error;
		}
		// remove one
		preprocessor->continuations[preprocessor->index - 1] = preprocessor_state_none;
		preprocessor->index--;
	}

	// check if we are at the end of the outer preprocessor block
	if (preprocessor->index == 0) {
		return preprocessor_outcome_goto_next;
	}

	// update start_of_block to remove_until_end if we are in a block that should be removed
	if (preprocessor->continuations[preprocessor->index - 1] == preprocessor_state_start_of_block) {
		if (strncmp(token->text, "#endif", 6) != 0) {
			// if not at the end of a block, then this means that everything should be skipped
			preprocessor->continuations[preprocessor->index - 1] = preprocessor_state_remove_until_end;
		}
	}
	else if (skip_current_block_count == 0) {
		// upgrade to the start of the block if we are going to keep this set of blocks
		preprocessor->continuations[preprocessor->index - 1] = preprocessor_state_start_of_block;
	}

	// adjust if we should skip the current blocks based on the current_result
	if (preprocessor->continuations[preprocessor->index - 1] == preprocessor_state_remove_until_end) {
		skip_current_block_count = 1;
	}

	// check if we do not need to skip any blocks
	if (skip_current_block_count == 0) {
		// we want to keep this set of basic blocks, always read next token
		return preprocessor_outcome_goto_next;
	}

	// skip tokens as necessary

	while (1) {
		// read next token
		// Disable recursive directive filtering while scanning skipped text.
		token->skip_preprocessor_check = 1;
		{
			token = tokenizer_next(token);
		}
		token->skip_preprocessor_check = 0;
		if (token->token == PRE_PROCESSOR) {
			// when at the top level, stop at next #elif, #else, etc.
			if (skip_current_block_count == 1) {
				if (strncmp(token->text, "#else", 5) == 0) {
					// continue to next token
					return preprocessor_outcome_goto_next;
				}
				else if (strncmp(token->text, "#endif", 6) == 0 ||
					strncmp(token->text, "#elif", 5) == 0 ||
					strncmp(token->text, "#elnif", 6) == 0) {
					// need to loop back to the top and check this new token
					return preprocessor_outcome_loop;
				}
			}

			// check for nested preprocessor directives
			if (strncmp(token->text, "#if", 3) == 0) {
				skip_current_block_count++;
			}
			else if (strncmp(token->text, "#endif", 6) == 0) {
				skip_current_block_count--;
			}
		}
		else if (token->token == END_OF_FILE || token->token == INVALID) {
			return preprocessor_outcome_return;
		}
	}
}

