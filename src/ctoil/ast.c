
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "ast.h"
#include "malloc_tracked.h"

// AST nodes are plain owning structs.  Factory functions zero every owned field,
// and destroy/copy helpers encode the ownership rules used by parser and emitters.

//
// Factory functions
//

expression_def* expression_def_create() {
	expression_def* expression = (expression_def*)malloc(sizeof(expression_def));
	if (expression == NULL) return NULL;
	expression->left = NULL;
	expression->right = NULL;
	expression->operand = NULL;
	expression->kind = expression_kind_none;
	expression->modifier = expression_operand_modifier_none;
	expression->dereference_count = 0;
	expression->cast_dereference_count = 0;
	expression->is_grouped = 0;
	expression->operator = NULL;
	expression->array_details = NULL;
	expression->function_parameters = NULL;
	return expression;
}

void expression_def_destroy(expression_def* expression) {
	if (expression == NULL) return;
	if (expression->operand != NULL) free(expression->operand);
	if (expression->operator != NULL) free(expression->operator);
	if (expression->left != NULL) expression_def_destroy(expression->left);
	if (expression->right != NULL) expression_def_destroy(expression->right);
	// iterate through the array details and free them
	if (expression->array_details != NULL) {
		for (int i = 0; i < expression->array_details->length; i++) {
			expression_def_destroy((expression_def*)list_get(expression->array_details, i));
		}
		list_destroy(expression->array_details);
	}
	// iterate through the function parameters and free them
	if (expression->function_parameters != NULL) {
		for (int i = 0; i < expression->function_parameters->length; i++) {
			expression_def_destroy((expression_def*)list_get(expression->function_parameters, i));
		}
		list_destroy(expression->function_parameters);
	}
	free(expression);
}

// Deep copy uses void+static-result pattern because the transpiler cannot handle
// non-void self-recursive functions (void recursion like expression_def_destroy works fine).
static expression_def* g_copy_result;

static char* ast_strdup(const char* src) {
	if (src == NULL) return NULL;
	size_t len = strlen(src);
	char* dst = (char*)malloc(len + 1);
	if (dst != NULL) {
		strcpy_s(dst, len + 1, src);
	}
	return dst;
}

static void expression_def_copy_void(const expression_def* src);

static void list_of_expression_def_copy_void(const list* src, list* dst_list) {
	// Lists own their expression entries, so a copy must clone every child expression.
	for (int i = 0; i < src->length; i++) {
		expression_def* src_expr = (expression_def*)list_get((list*)src, i);
		expression_def_copy_void(src_expr);
		list_add(dst_list, g_copy_result);
	}
}

static void expression_def_copy_void(const expression_def* src) {
	if (src == NULL) {
		g_copy_result = NULL;
		return;
	}
	
	expression_def* new_expr = expression_def_create();
	if (new_expr == NULL) {
		g_copy_result = NULL;
		return;
	}
	
	new_expr->kind = src->kind;
	new_expr->modifier = src->modifier;
	new_expr->dereference_count = src->dereference_count;
	new_expr->cast_dereference_count = src->cast_dereference_count;
	new_expr->operator = ast_strdup(src->operator);
	new_expr->operand = ast_strdup(src->operand);
	
	expression_def_copy_void(src->left);
	new_expr->left = g_copy_result;
	expression_def_copy_void(src->right);
	new_expr->right = g_copy_result;
	
	if (src->array_details != NULL) {
		new_expr->array_details = list_create(src->array_details->length);
		list_of_expression_def_copy_void(src->array_details, new_expr->array_details);
	}
	
	if (src->function_parameters != NULL) {
		new_expr->function_parameters = list_create(src->function_parameters->length);
		list_of_expression_def_copy_void(src->function_parameters, new_expr->function_parameters);
	}
	
	g_copy_result = new_expr;
}

expression_def* expression_def_copy(const expression_def* src) {
	expression_def_copy_void(src);
	return g_copy_result;
}

variable_def* variable_def_create() {
	variable_def* variable = (variable_def*)malloc(sizeof(variable_def));
	if (variable == NULL) return NULL;
	variable->name = NULL;
	variable->type_name = NULL;
	variable->kind = variable_kind_none;
	variable->array_sizes = list_create(2);
	variable->dereference_count = 0;
	variable->assignment_operator = NULL;
	variable->initialization_expression = NULL;
	return variable;
}

void variable_def_destroy(variable_def* var) {
	if (var == NULL) return;
	if (var->name != NULL) free(var->name);
	if (var->type_name != NULL) free(var->type_name);
	if (var->assignment_operator != NULL) free(var->assignment_operator);
	if (var->initialization_expression != NULL) expression_def_destroy(var->initialization_expression);
	if (var->array_sizes != NULL) {
		for (int i = 0; i < var->array_sizes->length; i++) {
			expression_def* cur = (expression_def*)list_get(var->array_sizes, i);
			expression_def_destroy(cur);
		}
		list_destroy(var->array_sizes);
	}
	free(var);
}

variable_collection* variable_collection_create() {
	variable_collection* member = (variable_collection*)malloc(sizeof(variable_collection));
	if (member == NULL) return NULL;
	member->next = NULL;
	member->slot_number = 0;
	member->variable = variable_def_create();
	if (member->variable == NULL) {
		free(member);
		return NULL;
	}
	member->variable->kind = variable_kind_variable;
	return member;
}

void variable_collection_destroy(variable_collection* members) {
	// free members
	variable_collection* cur = members;
	while (cur != NULL) {
		variable_collection* next = cur->next;
		if (cur->variable != NULL) {
			variable_def_destroy(cur->variable);
		}
		free(cur);
		cur = next;
	}
}

type_def* type_def_create() {
	type_def* type = (type_def*)malloc(sizeof(type_def));
	if (type == NULL) return NULL;
	type->names = NULL;
	type->full_name = NULL;
	type->members = NULL;
	type->kind = type_kind_none;
	return type;
}

void type_def_destroy(type_def* type, int keep_members) {
	if (type == NULL) return;
	if (type->names != NULL) variable_collection_destroy(type->names);
	if (type->full_name != NULL) free(type->full_name);
	if (keep_members == 0 && type->members != NULL) {
		// Some parser paths transfer member ownership to another type node.
		variable_collection_destroy(type->members);
	}
	free(type);
}

function_def* function_def_create() {
	function_def* function = (function_def*)malloc(sizeof(function_def));
	if (function == NULL) return NULL;
	function->kind = function_kind_none;
	function->name = NULL;
	function->return_type = NULL;
	function->return_dereference_count = 0;
	function->parameters = NULL;
	function->basic_blocks = NULL;
	return function;
}

void function_def_destroy(function_def* function) {
	if (function == NULL) return;
	if (function->name != NULL) free(function->name);
	if (function->return_type != NULL) free(function->return_type);
	if (function->parameters != NULL) variable_collection_destroy(function->parameters);
	if (function->basic_blocks != NULL) {
		// iterate through the basic blocks and free them
		for (int i = 0; i < function->basic_blocks->length; i++) {
			basic_block_destroy((basic_block*)list_get(function->basic_blocks, i));
		}
		list_destroy(function->basic_blocks);
	}
	free(function);
}

basic_block* basic_block_create() {
	basic_block* block = (basic_block*)malloc(sizeof(basic_block));
	if (block == NULL) return NULL;
	block->kind = basic_block_kind_none;
	block->variable = NULL;
	block->expression = NULL;
	block->type = NULL;
	block->function = NULL;
	// goto
	block->goto_label = NULL;
	// comment
	block->comment = NULL;
	// branch
	block->if_expression = NULL;
	block->is_else_if = 0;
	block->is_switch = 0;
	block->if_true_body = NULL;
	block->if_false_body = NULL;
	// loop
	block->loop_expression = NULL;
	block->loop_initialization = NULL;
	block->loop_body = NULL;
	// scope
	block->scope_level = 0;
	return block;
}

void basic_block_destroy(basic_block* block) {
	if (block == NULL) return;
	if (block->variable != NULL) variable_collection_destroy(block->variable);
	if (block->expression != NULL) expression_def_destroy(block->expression);
	if (block->type != NULL) type_def_destroy(block->type, 0);
	if (block->function != NULL) function_def_destroy(block->function);
	if (block->goto_label != NULL) free(block->goto_label);
	if (block->comment != NULL) free(block->comment);
	if (block->if_expression != NULL) expression_def_destroy(block->if_expression);
	if (block->if_true_body != NULL) {
		// iterate through the basic blocks and free them
		for (int i = 0; i < block->if_true_body->length; i++) {
			basic_block_destroy((basic_block*)list_get(block->if_true_body, i));
		}
		list_destroy(block->if_true_body);
	}
	if (block->if_false_body != NULL) {
		// iterate through the basic blocks and free them
		for (int i = 0; i < block->if_false_body->length; i++) {
			basic_block_destroy((basic_block*)list_get(block->if_false_body, i));
		}
		list_destroy(block->if_false_body);
	}
	if (block->loop_expression != NULL) expression_def_destroy(block->loop_expression);
	if (block->loop_initialization != NULL) variable_collection_destroy(block->loop_initialization);
	if (block->loop_body != NULL) {
		// iterate through the basic blocks and free them
		for (int i = 0; i < block->loop_body->length; i++) {
			basic_block_destroy((basic_block*)list_get(block->loop_body, i));
		}
		list_destroy(block->loop_body);
	}
	free(block);
}

//
// Copy functions with error handling
//

ast_error_t variable_def_copy(const variable_def* src, variable_def* dst) {
	if (src == NULL || dst == NULL) {
		return AST_ERROR_NULL_POINTER;
	}

	// Initialize all pointer fields to NULL for safe cleanup
	dst->name = NULL;
	dst->type_name = NULL;
	dst->assignment_operator = NULL;
	dst->initialization_expression = NULL;
	
	// Copy kind
	dst->kind = src->kind;
	
	// Copy name (required field)
	if (src->name != NULL) {
		size_t name_len = strlen(src->name);
		dst->name = (char*)malloc(name_len + 1);
		if (dst->name == NULL) {
			goto cleanup_on_error;
		}
		strcpy_s(dst->name, name_len + 1, src->name);
	}
	
	// Copy type name (optional field)
	if (src->type_name != NULL) {
		size_t type_len = strlen(src->type_name);
		dst->type_name = (char*)malloc(type_len + 1);
		if (dst->type_name == NULL) {
			goto cleanup_on_error;
		}
		strcpy_s(dst->type_name, type_len + 1, src->type_name);
	}
	
	// Copy array sizes (if present)
	if (src->array_sizes != NULL && src->array_sizes->length > 0) {
		if (dst->array_sizes == NULL) {
			dst->array_sizes = list_create(src->array_sizes->length);
			if (dst->array_sizes == NULL) {
				goto cleanup_on_error;
			}
		}
		
		for (int i = 0; i < src->array_sizes->length; i++) {
			expression_def* src_size = (expression_def*)list_get(src->array_sizes, i);
			expression_def* dst_size = expression_def_copy(src_size);
			if (src_size != NULL && dst_size == NULL) {
				goto cleanup_on_error;
			}
			
			list_add(dst->array_sizes, (void*)dst_size);
		}
	}
	
	// Copy dereference count
	dst->dereference_count = src->dereference_count;
	
	// Copy assignment operator (optional field)
	if (src->assignment_operator != NULL) {
		size_t op_len = strlen(src->assignment_operator);
		dst->assignment_operator = (char*)malloc(op_len + 1);
		if (dst->assignment_operator == NULL) {
			goto cleanup_on_error;
		}
		strcpy_s(dst->assignment_operator, op_len + 1, src->assignment_operator);
	}
	
	// Copy initialization expression (optional field)
	if (src->initialization_expression != NULL) {
		dst->initialization_expression = expression_def_copy(src->initialization_expression);
		if (dst->initialization_expression == NULL) {
			goto cleanup_on_error;
		}
	}
	
	return AST_SUCCESS;

cleanup_on_error:
	// Roll back partially copied fields so callers can reuse or destroy dst safely.
	// Clean up any allocated memory
	if (dst->name != NULL) {
		free(dst->name);
		dst->name = NULL;
	}
	if (dst->type_name != NULL) {
		free(dst->type_name);
		dst->type_name = NULL;
	}
	if (dst->assignment_operator != NULL) {
		free(dst->assignment_operator);
		dst->assignment_operator = NULL;
	}
	if (dst->initialization_expression != NULL) {
		expression_def_destroy(dst->initialization_expression);
		dst->initialization_expression = NULL;
	}
	if (dst->array_sizes != NULL) {
		for (int i = 0; i < dst->array_sizes->length; i++) {
			expression_def* cur = (expression_def*)list_get(dst->array_sizes, i);
			expression_def_destroy(cur);
		}
		list_destroy(dst->array_sizes);
		dst->array_sizes = NULL;
	}
	
	return AST_ERROR_ALLOCATION_FAILED;
}

ast_error_t variable_collection_copy(const variable_collection* src, variable_collection* dst) {
	if (src == NULL || dst == NULL) {
		return AST_ERROR_NULL_POINTER;
	}
	
	// Copy slot number
	dst->slot_number = src->slot_number;
	
	// Copy variable definition
	return variable_def_copy(src->variable, dst->variable);
}
