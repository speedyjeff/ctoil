#pragma once

#include "tokens.h"
#include <stdio.h>

#define TOKENIZER_INLINE_TEXT_CAPACITY 1024

typedef struct tokenizer_token_struct {
	tokens token;
	char text[TOKENIZER_INLINE_TEXT_CAPACITY];

	// Public source location for diagnostics.
	char* file_name;
	int line;
	int column;

	FILE* internal_fp;
	char* internal_source;
	long internal_source_length;
	int internal_text_size;
	int internal_text_index;
	int internal_line;
	int internal_column;

	// internal pre-processor state
	int skip_preprocessor_check; // avoid reentrancy issues
	struct preprocessor_context_struct* preprocessor_context;
	int diagnostics_emitted;
} tokenizer_token;

tokenizer_token* tokenizer_open(const char*);
tokenizer_token* tokenizer_next(tokenizer_token*);
void tokenizer_close(tokenizer_token*);

long tokenizer_get_position(tokenizer_token*);
int tokenizer_set_position(tokenizer_token*, long);

int tokenizer_printf(const char* format, ...);
void tokenizer_error(tokenizer_token*, const char* format, ...);
int tokenizer_has_reported_error(tokenizer_token*);
