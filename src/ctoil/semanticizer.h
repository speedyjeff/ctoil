#pragma once

#include "expressions.h"
#include "list.h"
#include "tokenizer.h"
#include "ast.h"

// Parsed translation-unit state shared by semantic analysis and emitters.
typedef struct semanticizer_context_struct {
	// all types (type type_def*)
	list* all_types;

	// all global variables/defines (type variable_def*)
	list* all_variables;

	// all global functions (type function_def*)
	list* all_functions;

	// files that declared #pragma once (type char*, owned strings)
	list* pragma_once_files;
} semanticizer_context;

semanticizer_context* semanticizer_parse(semanticizer_context* context, tokenizer_token* token);
semanticizer_context* semanticizer_create();
void semanticizer_destroy(semanticizer_context* context);

// utility
long long string_to_numeric(char* text);
int char_to_numeric(const char* char_literal);
