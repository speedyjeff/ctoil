#pragma once

#include "semanticizer.h"
#include "tokenizer.h"

#define MAX_FULL_NAME_LENGTH 1024

// Classification returned by the lookahead parser before semantic AST creation.
typedef enum partial_declaration_type_enum {
	partial_declaration_type_invalid = 0,
	partial_declaration_type_type = 1,
	partial_declaration_type_variable = 2,
	partial_declaration_type_expression = 3,
	partial_declaration_type_function_or_pointer = 4,
	partial_declaration_type_function_pointer = 5,
	partial_declaration_type_if = 6,
	partial_declaration_type_do = 7,
	partial_declaration_type_while = 8,
	partial_declaration_type_for = 9,
	partial_declaration_type_switch = 10,
	partial_declaration_type_break = 11,
	partial_declaration_type_continue = 12,
	partial_declaration_type_return = 13,
	partial_declaration_type_goto = 14,
	partial_declaration_type_label = 15,
	partial_declaration_type_else = 16,
} partial_declaration_type;

typedef struct partial_declaration_struct {
	// Temporary spelling captured while deciding whether a token run is a type,
	// variable declaration, function declarator, or expression.
	int dereference_count;
	int has_struct;
	int has_union;
	int has_enum;
	int is_function;
	char type_name[MAX_FULL_NAME_LENGTH];
	char variable_name[MAX_FULL_NAME_LENGTH];
	char operator[MAX_FULL_NAME_LENGTH];
} partial_declaration;

void partial_declaration_initialize(partial_declaration* partial_declaration);
partial_declaration_type partial_declaration_parse(partial_declaration* partial_declaration, tokenizer_token* token);
