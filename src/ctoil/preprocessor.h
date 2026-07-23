#pragma once

#include "list.h"
#include "semanticizer.h"
#include "tokenizer.h"
#include "ast.h"

// Stack entry for nested conditional-preprocessor filtering.
typedef enum preprocessor_state_enum {
	preprocessor_state_none = 0,
	preprocessor_state_searching_for_start = 1,
	preprocessor_state_start_of_block = 2,
	preprocessor_state_remove_until_end = 3
} preprocessor_state;

typedef enum preprocessor_outcome_enum {
	preprocessor_outcome_none = 0,
	preprocessor_outcome_error = -1,    // error reading the preprocessor block
	preprocessor_outcome_goto_next = 1, // skip the current token and continue reading
	preprocessor_outcome_return = 2,    // no action, end of preprocessor block
	preprocessor_outcome_loop = 3       // check current token again for filtering
} preprocessor_outcome;

#define preprocessor_context_length 10
typedef struct preprocessor_context_struct {
	preprocessor_state continuations[preprocessor_context_length];
	int index;
	int length;
	// list of defines (variable_def*, owned)
	list* defines;
} preprocessor_context;

preprocessor_context* preprocessor_context_create();
void preprocessor_context_destroy(preprocessor_context* context);
preprocessor_outcome preprocessor_filter(tokenizer_token* token);

void preprocessor_add_define(tokenizer_token*, variable_def*);
int preprocessor_get_define(tokenizer_token*, int, variable_def**);
tokenizer_token* preprocessor_open_include(tokenizer_token*);
