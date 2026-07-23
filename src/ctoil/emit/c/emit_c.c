#include "emit_c.h"
#include "..\..\ast.h"
#include "..\..\semanticizer.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "..\..\malloc_tracked.h"

// C emitter used as a round-trip/debug backend. It writes normalized C from the
// semantic AST, so readability and preserving AST intent matter more than exact
// original source formatting.

static FILE* emit_output = NULL;
static int emit_indent_level = 0;
static int emit_at_line_start = 1;

static int emit_write_text(FILE* output, const char* text) {
	int count = 0;

	if (output == NULL || text == NULL) {
		return 0;
	}

	for (const char* cursor = text; *cursor != '\0'; cursor++) {
		if (emit_at_line_start != 0 && *cursor != '\n') {
			// Indent lazily so callers can use printf-style emission without
			// coordinating line-start state.
			for (int i = 0; i < emit_indent_level * 4; i++) {
				fputc(' ', output);
				count++;
			}
			emit_at_line_start = 0;
		}

		fputc(*cursor, output);
		count++;

		if (*cursor == '\n') {
			emit_at_line_start = 1;
		}
	}

	return count;
}

static void emit_push_indent(void) {
	emit_indent_level++;
}

static void emit_pop_indent(void) {
	if (emit_indent_level > 0) {
		emit_indent_level--;
	}
}

int emit_printf(const char* format, ...) {
	FILE* output = emit_output != NULL ? emit_output : stdout;
	char* formatted = NULL;
	va_list args;
	va_list count_args;
	int length = 0;
	int ret = 0;

	// Format first, then feed the text through emit_write_text so indentation is
	// applied consistently even for multi-line format strings.
	va_start(args, format);
	va_copy(count_args, args);
	length = _vscprintf(format, count_args);
	va_end(count_args);

	if (length < 0) {
		va_end(args);
		return length;
	}

	formatted = (char*)malloc((size_t)length + 1);
	if (formatted == NULL) {
		va_end(args);
		return -1;
	}

	vsprintf_s(formatted, (size_t)length + 1, format, args);
	va_end(args);
	ret = emit_write_text(output, formatted);
	free(formatted);
	return ret;
}

#define printf emit_printf

int emit_function(function_def* func);
int emit_expression(expression_def* exp);
int emit_expression_ex_flags(expression_def* exp, expression_def* parent, int flatten_assignment_comma);

int emit_expression_isleaf(expression_def* exp) {
	// check if the expression is a leaf node
	if (exp == NULL) return 0;
	if (exp->kind == expression_kind_constant ||
		exp->kind == expression_kind_constant_number ||
		exp->kind == expression_kind_constant_string ||
		exp->kind == expression_kind_constant_character ||
		exp->kind == expression_kind_variable ||
		exp->kind == expression_kind_macro) {
		return 1;
	}
	if (exp->left == NULL || exp->right == NULL) return 1;
	return 0;
}

int emit_expression_istenary(expression_def* exp) {
	// check if the expression is a ternary expression
	if (exp == NULL) return 0;
	if (exp->kind == expression_kind_operator &&
		exp->operator != NULL &&
		strcmp(exp->operator, ":") == 0) {
		return 1;
	}
	return 0;
}

int emit_expression_isparentref(expression_def* exp) {
	// check if the expression is a reference (eg. . or ->)
	if (exp == NULL) return 0;
	if (exp->operator != NULL &&
		(strcmp(exp->operator, ".") == 0 ||
		strcmp(exp->operator, "->") == 0)) {
		return 1;
	}
	return 0;
}

int emit_expression_iscomma(expression_def* exp) {
	if (exp == NULL ||
		exp->kind != expression_kind_operator ||
		exp->operator == NULL) {
		return 0;
	}

	return strcmp(exp->operator, ",") == 0;
}

int emit_expression_isassignment(expression_def* exp) {
	if (exp == NULL ||
		exp->kind != expression_kind_operator ||
		exp->operator == NULL) {
		return 0;
	}

	return strcmp(exp->operator, "=") == 0 ||
		strcmp(exp->operator, "+=") == 0 ||
		strcmp(exp->operator, "-=") == 0 ||
		strcmp(exp->operator, "*=") == 0 ||
		strcmp(exp->operator, "/=") == 0 ||
		strcmp(exp->operator, "%=") == 0 ||
		strcmp(exp->operator, "&=") == 0 ||
		strcmp(exp->operator, "^=") == 0 ||
		strcmp(exp->operator, "|=") == 0 ||
		strcmp(exp->operator, ">>=") == 0 ||
		strcmp(exp->operator, "<<=") == 0;
}

int emit_expression_contains_comma(expression_def* exp) {
	if (exp == NULL) return 0;
	if (exp->kind == expression_kind_operator &&
		exp->operator != NULL &&
		strcmp(exp->operator, ",") == 0) {
		return 1;
	}
	return emit_expression_contains_comma(exp->left) ||
		emit_expression_contains_comma(exp->right);
}

int emit_expression_operand(expression_def* exp) {
	if (exp == NULL || exp->operand == NULL) return 0;

	// Modifiers are stored on the operand node instead of as separate AST nodes.
	// prefix
	if (exp->modifier != expression_operand_modifier_none) {
		if (exp->modifier & expression_operand_modifier_not) printf("!");
		if (exp->modifier & expression_operand_modifier_bitwise_not) printf("~");
		if (exp->modifier & expression_operand_modifier_pre_increment) printf("++");
		if (exp->modifier & expression_operand_modifier_pre_decrement) printf("--");
		if (exp->modifier & expression_operand_modifier_addressof) printf("&");
		if (exp->modifier & expression_operand_modifier_dereference) {
			for (int i = 0; i < exp->dereference_count; i++) printf("*");
		}
		if (exp->modifier & expression_operand_modifier_boolean_cast) printf("!!");
		if (exp->modifier & expression_operand_modifier_negate) printf("-");
	}

	// operand
	switch (exp->kind) {
	case expression_kind_constant_number:
		printf("%s", exp->operand);
		break;
	case expression_kind_constant_string:
		// todo multi-line strings need a \ as a line break
		printf("\"%s\"", exp->operand);
		break;
	case expression_kind_constant_character:
		printf("'%s'", exp->operand);
		break;
	case expression_kind_cast:
	case expression_kind_function:
	case expression_kind_variable:
	case expression_kind_operator:
	case expression_kind_constant:
	case expression_kind_macro:
		printf("%s", exp->operand);
		break;
default: 
		return 0;
	}
	
	// suffix
	if (exp->modifier != expression_operand_modifier_none) {
		if (exp->modifier & expression_operand_modifier_cast_dereference) {
			for (int i = 0; i < exp->cast_dereference_count; i++) printf("*");
		}
	}

	return 1;
}

typedef enum emit_expression_array_options_enum {
	emit_expression_array_options_none = 0,
	emit_expression_array_options_init = 1,
	emit_expression_array_options_index = 2,
} emit_expression_array_options;

int emit_expression_array(expression_def* exp, emit_expression_array_options options) {
	// The same array_details list represents both initializer elements and
	// subscript expressions; options choose braces-vs-brackets behavior.
	for (int i = 0; i < exp->array_details->length; i++) {
		expression_def* cur = (expression_def*)exp->array_details->values[i];
		// prefix
		if (options & emit_expression_array_options_index) printf("[");
		// emit the expression
		if (emit_expression(cur) != 1) {
			printf("err: failed to emit array initialization expression\n");
			return 0;
		}
		// suffix
		if (options & emit_expression_array_options_init) {
			if (i < exp->array_details->length - 1) printf(", ");
		}
		if (options & emit_expression_array_options_index) printf("]");
	}

	return 1;
}

int emit_expression_ex_flags(expression_def* exp, expression_def* parent, int flatten_assignment_comma) {
	// nothing to emit
	if (exp == NULL) return 1;

	int include_param = 1;
	switch (exp->kind) {
	case expression_kind_array_initialization:
		printf("{");
		if (emit_expression_array(exp, emit_expression_array_options_init) != 1) {
			printf("err: failed to emit array initialization\n");
			return 0;
		}
		printf("}");

		if (exp->operator != NULL) {
			if (strcmp(exp->operator, "->") == 0 ||
				strcmp(exp->operator, ".") == 0) {
				printf("%s", exp->operator);
			}
			else {
				printf(" %s ", exp->operator);
			}
		}

		if (exp->right != NULL) {
			if (emit_expression_ex_flags(exp->right, exp, flatten_assignment_comma) != 1) {
				printf("err: failed to emit array initializer continuation\n");
				return 0;
			}
		}
		break;

	case expression_kind_constant:
	case expression_kind_constant_number:
	case expression_kind_constant_string:
	case expression_kind_constant_character:
	case expression_kind_variable:
	case expression_kind_operator:
	case expression_kind_function:
	case expression_kind_macro:
		// include the encapsulating param if it is not a leaf or ternary expression
		if (emit_expression_isleaf(exp) == 1) include_param = 0;
		if (emit_expression_istenary(exp) == 1) include_param = 0;
		if (emit_expression_isparentref(parent) == 1) include_param = 0;
		if (emit_expression_iscomma(parent) == 1 &&
			emit_expression_iscomma(exp) == 1) {
			include_param = 0;
		}
		if (flatten_assignment_comma != 0 &&
			emit_expression_contains_comma(exp) == 1) {
			include_param = 0;
		}

		if (include_param != 0) printf("(");

		// Assignment RHS comma expressions need flatter output so `a = (b, c)`
		// round-trips as a single assignment instead of an over-parenthesized tree.
		int child_flatten_assignment_comma = flatten_assignment_comma;
		if (child_flatten_assignment_comma == 0 &&
			emit_expression_isassignment(exp) == 1 &&
			emit_expression_contains_comma(exp->right) == 1) {
			child_flatten_assignment_comma = 1;
		}

		// emit left
		if (exp->left != NULL) {
			if (emit_expression_ex_flags(exp->left, exp, child_flatten_assignment_comma) != 1) {
				printf("err: failed to emit left expression\n");
				return 0;
			}
		}

		// operand
		if (exp->operand != NULL) {
			if (emit_expression_operand(exp) != 1) {
				printf("err: failed to emit operand expression\n");
				return 0;
			}
		}

		// arrays
		if (exp->array_details != NULL) {
			// emit the array indices
			if (emit_expression_array(exp, emit_expression_array_options_index) != 1) {
				printf("err: failed to emit array initialization\n");
				return 0;
			}
		}

		// functions
		if (exp->function_parameters != NULL) {
			// emit the function parameters
			printf("(");
			for (int i = 0; i < exp->function_parameters->length; i++) {
				expression_def* cur = (expression_def*)exp->function_parameters->values[i];
				if (emit_expression(cur) != 1) {
					printf("err: failed to emit array index expression\n");
					return 0;
				}
				if (i < exp->function_parameters->length - 1) printf(", ");
			}
			printf(")");
		}

		if (exp->modifier & expression_operand_modifier_post_increment) printf("++");
		if (exp->modifier & expression_operand_modifier_post_decrement) printf("--");

		// operator
		if (exp->operator != NULL) {
			if (strcmp(exp->operator, "->") == 0 ||
				strcmp(exp->operator, ".") == 0) {
				printf("%s", exp->operator);
			}
			else {
				printf(" %s ", exp->operator);
			}
		}

		// emit right
		if (exp->right != NULL) {
			if (emit_expression_ex_flags(exp->right, exp, child_flatten_assignment_comma) != 1) {
				printf("err: failed to emit right expression\n");
				return 0;
			}
		}

		if (include_param != 0) printf(")");

		break;

		case expression_kind_compound_expression:
			// compound expressions have an outside operator that apply to the inner expression
			{
				int has_postfix =
					exp->array_details != NULL ||
					exp->function_parameters != NULL ||
					(exp->modifier & expression_operand_modifier_post_increment) != 0 ||
					(exp->modifier & expression_operand_modifier_post_decrement) != 0;

				// emit the expression
				printf("(");
				// Prefix modifiers wrap the inner expression, preserving forms like
				// `*p`, `&x`, `!!flag`, and grouped dereference/call chains.
				if (exp->modifier & expression_operand_modifier_not) printf("!");
				else if (exp->modifier & expression_operand_modifier_bitwise_not) printf("~");
				else if (exp->modifier & expression_operand_modifier_addressof) printf("&");
				else if (exp->modifier & expression_operand_modifier_dereference) {
					for (int i = 0; i < exp->dereference_count; i++) printf("*");
				}
				else if (exp->modifier & expression_operand_modifier_boolean_cast) printf("!!");
				else if (exp->modifier == expression_operand_modifier_none) {}
				else {
					printf("err: unknown compound expression modifier\n");
					return 0;
				}

				if (has_postfix == 0) {
					printf("(");
				}
			
				if (exp->left != NULL) {
					printf("err: dereference expression cannot have a left expression\n");
					return 0;
				}
				if (emit_expression_ex_flags(exp->right, exp, flatten_assignment_comma) != 1) {
					printf("err: failed to emit dereference expression\n");
					return 0;
				}
				if (has_postfix == 0) {
					printf(")");
				}
				printf(")");
			}

			// arrays
			if (exp->array_details != NULL) {
				// emit the array indices
				if (emit_expression_array(exp, emit_expression_array_options_index) != 1) {
					printf("err: failed to emit array initialization\n");
					return 0;
				}
			}

			if (exp->function_parameters != NULL) {
				printf("(");
				for (int i = 0; i < exp->function_parameters->length; i++) {
					expression_def* cur = (expression_def*)exp->function_parameters->values[i];
					if (emit_expression(cur) != 1) {
						printf("err: failed to emit function parameter expression\n");
						return 0;
					}
					if (i < exp->function_parameters->length - 1) printf(", ");
				}
				printf(")");
			}

			if (exp->modifier & expression_operand_modifier_post_increment) printf("++");
			if (exp->modifier & expression_operand_modifier_post_decrement) printf("--");

			break;

		case expression_kind_cast:
			// emit left
			if (exp->left != NULL) {
				if (emit_expression_ex_flags(exp->left, exp, flatten_assignment_comma) != 1) {
					printf("err: failed to emit left expression\n");
					return 0;
				}
			}

			// operand
			printf("(");
			if (emit_expression_operand(exp) != 1) {
				printf("err: failed to emit operand expression\n");
				return 0;
			}
			printf(")");

			// operator
			if (exp->operator != NULL) {
				printf("err: cast expression cannot have an operator\n");
				return 0;
			}

			// emit right
			if (exp->right != NULL) {
				//printf("(");
				if (emit_expression_ex_flags(exp->right, exp, flatten_assignment_comma) != 1) {
					printf("err: failed to emit right expression\n");
					return 0;
				}
				//printf(")");
			}

			if (exp->array_details != NULL) {
				if (emit_expression_array(exp, emit_expression_array_options_index) != 1) {
					printf("err: failed to emit cast array index\n");
					return 0;
				}
			}

			if (exp->function_parameters != NULL) {
				printf("(");
				for (int i = 0; i < exp->function_parameters->length; i++) {
					expression_def* cur = (expression_def*)exp->function_parameters->values[i];
					if (emit_expression(cur) != 1) {
						printf("err: failed to emit cast function parameter\n");
						return 0;
					}
					if (i < exp->function_parameters->length - 1) printf(", ");
				}
				printf(")");
			}

			if (exp->modifier & expression_operand_modifier_post_increment) printf("++");
			if (exp->modifier & expression_operand_modifier_post_decrement) printf("--");

			break;

	default:
		return 0;
	}


	return 1;
}
int emit_expression_ex(expression_def* exp, expression_def* parent) {
	return emit_expression_ex_flags(exp, parent, 0 /* flatten_assignment_comma */);
}
int emit_expression(expression_def* exp) { return emit_expression_ex_flags(exp, NULL /* parent */, 0 /* flatten_assignment_comma */); }

typedef enum emit_variable_options_enum {
	emit_variable_options_none = 0,
	emit_variable_options_typename = 1,
	emit_variable_options_single_typename = 2,
	emit_variable_options_as_parameter = 4,
	emit_variable_options_enum_member = 8,
} emit_variable_options;

int emit_variable(variable_def* variable, emit_variable_options options) {
	if (variable == NULL) return 0;

	if (variable->name == NULL &&
		(variable->type_name == NULL || variable->type_name[0] == '\0') &&
		variable->initialization_expression != NULL) {
		// For-loop increment expressions are stored in variable slots for reuse
		// by loop lowering, but emit as expression statements.
		if (emit_expression(variable->initialization_expression) != 1) {
			printf("err: failed to emit expression-style variable initializer\n");
			return 0;
		}
		if ((options & emit_variable_options_as_parameter) == 0 &&
			(options & emit_variable_options_enum_member) == 0) printf(";\n");
		return 1;
	}

	switch (variable->kind) {
	case variable_kind_varargs:
		printf("...");
		break;

	case variable_kind_define:
		// emit define
		printf("#define %s", variable->name);
		if (variable->initialization_expression != NULL) {
			printf(" ");
			if (emit_expression(variable->initialization_expression) != 1) {
				printf("err: failed to emit define initialization expression\n");
				return 0;
			}
		}
		printf("\n");
		break;

	case variable_kind_variable:
	case variable_kind_array_variable:
		// emit variable
		int printed_type_name = 0;
		if ((options & emit_variable_options_enum_member) == 0 &&
			(options & emit_variable_options_typename ||
			 options & emit_variable_options_single_typename)) {
			if (variable->type_name != NULL && strlen(variable->type_name) > 0) {
				// type information
				printf("%s", variable->type_name);
				printed_type_name = 1;
			}
		}

		if (printed_type_name != 0 &&
			(variable->name != NULL ||
			 variable->dereference_count > 0 ||
			 (variable->kind & variable_kind_array_variable))) {
			printf(" ");
		}

		for (int i = 0; i < variable->dereference_count; i++) printf("*");

		// variable name
		if (variable->name != NULL) {
			printf("%s", variable->name);
		}

		// array
		if (variable->kind & variable_kind_array_variable) {
			for (int i = 0; i < variable->array_sizes->length; i++) {
				expression_def* exp = list_get(variable->array_sizes, i);
				printf("[");
				emit_expression(exp);
				printf("]");
			}
		}

		// expression
		if (variable->initialization_expression != NULL) {
			printf(" %s ", variable->assignment_operator);
			if (emit_expression(variable->initialization_expression) != 1) {
				printf("err: failed to emit variable initialization expression\n");
				return 0;
			}
		}

		// end of the variable
		if ((options & emit_variable_options_as_parameter) == 0 &&
			(options & emit_variable_options_enum_member) == 0) printf(";\n");

		break;

	default:
		printf("err: unknown variable kind %d\n", variable->kind);
		return 0;
	}


	return 1;
}

int emit_variable_collection(variable_collection* collection, emit_variable_options options) {
	if (collection == NULL) return 1;

	variable_collection* cur = collection;
	while (cur != NULL) {
		variable_collection* next = cur->next;
		if (emit_variable(cur->variable, options) != 1) {
			printf("err: failed to emit variable\n");
			return 0;
		}

		if (options & emit_variable_options_enum_member) {
			if (next != NULL) printf(",\n");
			else printf("\n");
		}
		else if (next != NULL) {
			if (options & emit_variable_options_as_parameter) printf(", ");
		}

		// advance
		cur = next;

		// update options
		if (options & emit_variable_options_single_typename) {
			// `int a, b` prints the shared type only for the first entry.
			// clear this option
			options = (emit_variable_options)(options & ~emit_variable_options_single_typename);
		}
	}

	return 1;
}

int emit_type(type_def* type) {
	if (type == NULL) return 0;

	if (type->kind == type_kind_none) return 0;

	// emit signature and members
	printf("typedef %s {\n", type->full_name);
	emit_push_indent();
	if (emit_variable_collection(
		type->members,
		type->kind & type_kind_enum ? emit_variable_options_enum_member : emit_variable_options_typename) != 1) {
		printf("err: failed to emit type members\n");
		emit_pop_indent();
		return 0;
	}
	emit_pop_indent();
	printf("}");

	// emit short names
	variable_collection* names = type->names;
	while (names != NULL) {
		printf(" %s", names->variable->name);
		names = names->next;
		if (names != NULL) printf(",");
	}
	printf(";\n");
	printf("\n");

	return 1;
}

int emit_basic_blocks(list* basic_blocks) {
	if (basic_blocks == NULL) return 0;

	// Scope-change pseudo blocks restore nested local scopes lost during flat AST
	// collection inside function bodies.
	// iterate through the basic blocks
	int prv_scope_level = 0;
	for (int i = 0; i < basic_blocks->length; i++) {
		basic_block* block = (basic_block*)basic_blocks->values[i];

		if (block == NULL) return 0;

		// emit the basic block
		basic_block* inner_block = NULL;
		int add_enclosing_brackets = 0;
		switch (block->kind) {
		case basic_block_kind_variable:
			if (emit_variable_collection(block->variable, emit_variable_options_typename) != 1) {
				printf("err: failed to emit variable collection\n");
				return 0;
			}
			break;

		case basic_block_kind_expression:
			if (emit_expression(block->expression) != 1) {
				printf("err: failed to emit expression\n");
				return 0;
			}
			printf(";\n");
			break;

		case basic_block_kind_type:
			if (emit_type(block->type) != 1) {
				printf("err: failed to emit type\n");
				return 0;
			}
			break;

		case basic_block_kind_function:
			if (emit_function(block->function) != 1) {
				printf("err: failed to emit function\n");
				return 0;
			}
			break;

		case basic_block_kind_return:
			printf("return");
			if (block->expression != NULL) {
				printf(" ");
				if (emit_expression(block->expression) != 1) {
					printf("err: failed to emit return expression\n");
					return 0;
				}
			}
			printf(";\n");
			break;

		case basic_block_kind_break:
			printf("break;\n");
			break;

		case basic_block_kind_continue:
			printf("continue;\n");
			break;

		case basic_block_kind_goto_source:
			printf("goto %s;\n", block->goto_label);
			break;

		case basic_block_kind_goto_destination:
			printf("%s:\n", block->goto_label);
			break;

		case basic_block_kind_if:
			printf("if (");
			if (emit_expression(block->if_expression) != 1) {
				printf("err: failed to emit if expression\n");
				return 0;
			}
			printf(") {\n");
			emit_push_indent();
			if (block->if_true_body != NULL) {
				if (emit_basic_blocks(block->if_true_body) != 1) {
					printf("err: failed to emit if true body\n");
					emit_pop_indent();
					return 0;
				}
			}
			emit_pop_indent();
			printf("}\n");
			if (block->if_false_body != NULL) {
				printf("else ");
				// check if we need to add {}'s (or emitting the expression is an if that extends the else)
				if (block->if_false_body->length >= 1) {
					inner_block = (basic_block*)block->if_false_body->values[0];
					// check if this is an else if block
					if (inner_block->kind != basic_block_kind_if || inner_block->is_else_if == 0) {
						add_enclosing_brackets = 1;
					}
				}

				// emit the else block
				if (add_enclosing_brackets == 1) {
					printf("{\n");
					emit_push_indent();
				}
				if (emit_basic_blocks(block->if_false_body) != 1) {
					printf("err: failed to emit if false body\n");
					if (add_enclosing_brackets == 1) emit_pop_indent();
					return 0;
				}
				if (add_enclosing_brackets == 1) {
					emit_pop_indent();
					printf("}\n");
				}
			}
			break;

		case basic_block_kind_while:
			if (block->loop_initialization != NULL) {
				if (emit_variable_collection(block->loop_initialization, emit_variable_options_typename) != 1) {
					printf("err: failed to emit while initialization\n");
					return 0;
				}
			}
			printf("while (");
			if (emit_expression(block->loop_expression) != 1) {
				printf("err: failed to emit while expression\n");
				return 0;
			}
			printf(") {\n");
			emit_push_indent();
			if (emit_basic_blocks(block->loop_body) != 1) {
				printf("err: failed to emit while body\n");
				emit_pop_indent();
				return 0;
			}
			emit_pop_indent();
			printf("}\n");
			break;

		case basic_block_kind_do_while:
			if (block->loop_initialization != NULL) {
				if (emit_variable_collection(block->loop_initialization, emit_variable_options_typename) != 1) {
					printf("err: failed to emit do while initialization\n");
					return 0;
				}
			}
			printf("do {\n");
			emit_push_indent();
			if (emit_basic_blocks(block->loop_body) != 1) {
				printf("err: failed to emit do while body\n");
				emit_pop_indent();
				return 0;
			}
			emit_pop_indent();
			printf("} while (");
			if (emit_expression(block->loop_expression) != 1) {
				printf("err: failed to emit do while expression\n");
				return 0;
			}
			printf(");\n");
			break;

		case basic_block_kind_for:
			printf("for (");
			if (block->loop_initialization != NULL) {
				if (emit_variable_collection(block->loop_initialization, emit_variable_options_single_typename | emit_variable_options_as_parameter) != 1) {
					printf("err: failed to emit for initialization\n");
					return 0;
				}
			}
			printf(";");
			if (block->loop_expression != NULL) {
				if (emit_expression(block->loop_expression) != 1) {
					printf("err: failed to emit for expression\n");
					return 0;
				}
			}
			printf(";) {\n");
			emit_push_indent();
			if (emit_basic_blocks(block->loop_body) != 1) {
				printf("err: failed to emit for body\n");
				emit_pop_indent();
				return 0;
			}
			emit_pop_indent();
			printf("}\n");
			break;

		case basic_block_kind_scopechange:
			if (block->scope_level < prv_scope_level) {
				// close the previous scope
				emit_pop_indent();
				printf("} // %d\n", block->scope_level);
			}
			else if (block->scope_level > prv_scope_level) {
				// open a new scope
				printf("{ // %d\n", block->scope_level);
				emit_push_indent();
			}
			prv_scope_level = block->scope_level;
			break;

		case basic_block_kind_comment:
			// processed after switch
			break;

		default:
			printf("unknown block kind: %d\n", block->kind);
			break;
		}

		// comments
		if (block->comment != NULL) {
			// emit the comment
			printf("// %s\n", block->comment);
		}
	}

	return 1;
}

int emit_function(function_def* func) {
	if (func == NULL) return 0;

	// all methods need a kind
	if (func->kind == function_kind_none) return 0;

	int dereference_count = func->return_dereference_count;

	// function pointer
	if (func->kind == function_kind_pointer) {
		printf("typedef ");
		// The AST stores the pointer dereference on the return type; C typedef
		// spelling moves one `*` into `(*name)`.
		// the ref count includes the deference for the definition
		if (dereference_count > 0) dereference_count--;
	}

	// function return type and name
	printf("%s", func->return_type);
	for (int i = 0; i < dereference_count; i++) printf("*");

	// function name
	if (func->kind == function_kind_pointer) {
		printf(" (*%s)", func->name);
	}
	else {
		printf(" %s", func->name);
	}

	// function parameters
	printf("(");
	if (func->parameters != NULL) {
		if (emit_variable_collection(func->parameters, emit_variable_options_typename | emit_variable_options_as_parameter) != 1) {
			printf("err: failed to emit function parameters\n");
			return 0;
		}
	}
	printf(")");

	if (func->kind == function_kind_definition ||
		func->kind == function_kind_pointer) {
		// end of the function declaration/pointer
		printf(";\n");
	}
	else {
		// function body
		printf(" {\n");
		emit_push_indent();
		if (emit_basic_blocks(func->basic_blocks) != 1) {
			printf("err: failed to emit function body\n");
			emit_pop_indent();
			return 0;
		}
		emit_pop_indent();
		printf("}\n");
	}

	printf("\n");

	return 1;
}


static int emit_source_c_internal(semanticizer_context* context) {
	if (context == NULL) return 0;

	// Emit declarations in semanticizer order: types first, then globals/defines,
	// then functions that may depend on those declarations.
	// display all the types
	for (int i = 0; i < context->all_types->length; i++) {
		type_def* type = (type_def*)context->all_types->values[i];
		if (emit_type(type) != 1) {
			printf("err: failed to emit type\n");
			return 0;
		}
	}

	// display all the variables/defines
	for (int i = 0; i < context->all_variables->length; i++) {
		variable_def* define = (variable_def*)context->all_variables->values[i];
		emit_variable_options options =
			(define->kind & (variable_kind_variable | variable_kind_array_variable)) != 0
			? emit_variable_options_typename
			: emit_variable_options_none;
		if (emit_variable(define, options) != 1) {
			printf("err: failed to emit variable\n");
			return 0;
		}
	}

	// functions
	for (int i = 0; i < context->all_functions->length; i++) {
		function_def* func = (function_def*)context->all_functions->values[i];
		if (emit_function(func) != 1) {
			printf("err: failed to emit function\n");
			return 0;
		}
	}

	return 1;
}

int emit_source_c_to_file(semanticizer_context* context, FILE* output) {
	FILE* previous_output = emit_output;
	int previous_indent_level = emit_indent_level;
	int previous_at_line_start = emit_at_line_start;
	// Preserve global emitter state so tests can call this recursively/serially.
	emit_output = output != NULL ? output : stdout;
	emit_indent_level = 0;
	emit_at_line_start = 1;
	int ret = emit_source_c_internal(context);
	fflush(emit_output);
	emit_output = previous_output;
	emit_indent_level = previous_indent_level;
	emit_at_line_start = previous_at_line_start;
	return ret;
}

int emit_source_c(semanticizer_context* context) {
	return emit_source_c_to_file(context, stdout);
}
