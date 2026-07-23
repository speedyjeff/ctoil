#pragma once

#include "list.h"

// Shared AST representation for the parser, semanticizer, and emitters.
// Most string/list pointers are owned by their containing node.

// Error codes for AST operations
typedef enum {
	AST_SUCCESS = 0,
	AST_ERROR_NULL_POINTER = -1,
	AST_ERROR_ALLOCATION_FAILED = -2,
	AST_ERROR_INVALID_ARGUMENT = -3
} ast_error_t;

// Expression operand modifiers (bit flags for combining multiple modifiers)
typedef enum expression_operand_modifier_enum {
	expression_operand_modifier_none = 0,
	expression_operand_modifier_dereference = (1 << 0),      // 1   - * operator
	expression_operand_modifier_not = (1 << 1),              // 2   - ! operator
	expression_operand_modifier_bitwise_not = (1 << 2),      // 4   - ~ operator
	expression_operand_modifier_pre_increment = (1 << 3),    // 8   - ++variable
	expression_operand_modifier_pre_decrement = (1 << 4),    // 16  - --variable
	expression_operand_modifier_post_increment = (1 << 5),   // 32  - variable++
	expression_operand_modifier_post_decrement = (1 << 6),   // 64  - variable--
	expression_operand_modifier_addressof = (1 << 7),        // 128 - & operator
	expression_operand_modifier_boolean_cast = (1 << 9),     // 512 - !! operator
	expression_operand_modifier_cast_dereference = (1 << 10),// 1024 - cast then dereference
	expression_operand_modifier_negate = (1 << 11)           // 2048 - unary minus
}expression_operand_modifier;

// Expression types (bit flags where applicable, hierarchical otherwise)
typedef enum expression_kind_enum {
	expression_kind_none = 0,
	expression_kind_constant = (1 << 2),         // 4  - parent type for constants
	expression_kind_constant_number = (1 << 2) | 1,     // 5  - numeric constant
	expression_kind_constant_string = (1 << 2) | 2,     // 6  - string literal
	expression_kind_constant_character = (1 << 2) | 3,  // 7  - character literal
	expression_kind_function = (1 << 3),         // 8  - function call
	expression_kind_variable = (1 << 4),         // 16 - variable reference
	expression_kind_array_initialization = (1 << 5),    // 32 - array initializer
	expression_kind_cast = (1 << 6),             // 64 - type cast
	expression_kind_operator = (1 << 7),         // 128 - binary/ternary operator
	expression_kind_compound_expression = (1 << 8),     // 256 - compound expression
	expression_kind_macro = (1 << 9),            // 512 - macro expansion
}expression_kind;

typedef struct expression_def_struct {
	expression_kind kind;
	// Expression nodes form a binary tree; postfix/member details live on the right chain.
	char* operand; 
	expression_operand_modifier modifier;
	int dereference_count;
	int cast_dereference_count;
	int is_grouped; // set to 1 when expression was inside parentheses

	// list of expression_def* (eg. function parameters)
	list* function_parameters;
	// list of expression_def* (eg. numbers and identifiers)
	list* array_details;

	// tree of expressions
	char* operator;
	struct expression_def_struct* left; // or true in the case of ternary (eg. operator == ?)
	struct expression_def_struct* right; // or false in the case of ternary (eg. operator == ?)
} expression_def;

typedef enum variable_kind_enum {
	variable_kind_none = 0,
	variable_kind_variable = 1,
	variable_kind_array_variable = 2,
	variable_kind_define = 4,
	variable_kind_varargs = 8,
} variable_kind;

typedef struct variable_def_struct {
	variable_kind kind;
	char* name;
	char* type_name; // todo make this a list
	int dereference_count;
	// list of expression_def*
	list* array_sizes;

	char* assignment_operator;

	// expression for initialization
	expression_def* initialization_expression;
}variable_def;

// Linked list of variables with slot numbering (for unions, members share slot numbers)
typedef struct variable_collection_struct {
	variable_def* variable;
	// for unions they have the same slot number
	int slot_number;
	// linked list
	struct variable_collection_struct* next;
} variable_collection;

typedef enum type_kind_enum {
	type_kind_none = 0,
	type_kind_struct = 1,
	type_kind_union = 2,
	type_kind_enum = 4,
	type_kind_inner_type = 8
} type_kind;

typedef struct type_def_struct {
	type_kind kind;
	// short names
	variable_collection* names;
	// full name (eg. struct foo)
	char* full_name;

	// members
	variable_collection* members;
} type_def;

typedef enum function_kind_enum {
	function_kind_none = 0,
	function_kind_definition = 1,
	function_kind_pointer = 2,
	function_kind_with_body = 4
} function_kind;

typedef struct function_def_struct {
	function_kind kind;
	char* return_type; // todo make this a list
	int return_dereference_count;
	char* name;
	variable_collection* parameters;

	list* basic_blocks;
} function_def;

typedef enum basic_block_kind_enum {
	basic_block_kind_none = 0,
	basic_block_kind_variable = 1,
	basic_block_kind_expression = 2,
	basic_block_kind_type = 4,
	basic_block_kind_function = 8,
	basic_block_kind_return = 16,
	basic_block_kind_break = 32,
	basic_block_kind_continue = 64,
	basic_block_kind_goto_source = 128,
	basic_block_kind_goto_destination = 256,
	basic_block_kind_if = 512,
	basic_block_kind_while = 1024,
	basic_block_kind_do_while = 2048,
	basic_block_kind_for = 4096,
	basic_block_kind_scopechange = 8192,
	basic_block_kind_comment = 16384,
} basic_block_kind;

typedef struct basic_block_struct {
	basic_block_kind kind;

	// Exactly one of these payload groups is normally populated based on kind.
	// basic_block_kind_variable
	variable_collection* variable;

	// basic_block_kind_expression / basic_block_kind_return
	expression_def* expression;

	// basic_block_kind_type
	type_def* type;

	// basic_block_kind_function
	function_def* function;

	// basic_block_kind_goto_destination / basic_block_kind_goto_source
	char* goto_label;

	// comment (any block can have a comment)
	char* comment;

	// basic_block_kind_if
	expression_def* if_expression;
	int is_else_if;
	int is_switch; // set when this if-chain was converted from a switch statement
	// (lists of basic_block*)
	list* if_true_body;
	list* if_false_body;

	// scope (eg. int a; { int b; } {int b; })
	int scope_level; // for tracking nested scopes

	// basic_block_kind_for
	variable_collection* loop_initialization;
	// basic_block_kind_while / basic_block_kind_do_while / basic_block_kind_for
	expression_def* loop_expression;
	// (lists of basic_block*)
	list* loop_body;
} basic_block;

// expression_def
expression_def* expression_def_create();
void expression_def_destroy(expression_def* expression);
// Creates a deep copy of the expression. Returns NULL on allocation failure.
expression_def* expression_def_copy(const expression_def* src);

// variable_def
variable_def* variable_def_create();
void variable_def_destroy(variable_def* var);
// Copies variable definition from src to dst. Caller must ensure dst is initialized.
// Returns AST_SUCCESS on success, error code on failure.
ast_error_t variable_def_copy(const variable_def* src, variable_def* dst);

// variable_collection
variable_collection* variable_collection_create();
void variable_collection_destroy(variable_collection* members);
ast_error_t variable_collection_copy(const variable_collection* src, variable_collection* dst);

// type_def
type_def* type_def_create();
// Destroys type definition. If keep_members is non-zero, members are not freed
// (useful when members are owned elsewhere).
void type_def_destroy(type_def* type, int keep_members);

// function_def
function_def* function_def_create();
void function_def_destroy(function_def* function);

// basic_block
basic_block* basic_block_create();
void basic_block_destroy(basic_block* block);
