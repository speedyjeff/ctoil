#include "emit_il.h"
#include "..\..\ast.h"
#include "..\..\semanticizer.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "..\..\malloc_tracked.h"
#include "standard_lib.h"
#include "emit_il_stack.h"
#include "emit_il_ops.h"

static FILE* emit_output = NULL;
static char emit_il_pal_file_path[512] = { 0 };
static int emit_il_strict_unsupported = 0;
static int emit_il_object_mode = 0;
static char emit_il_module_name[256] = { 0 };
#define EMIT_IL_ASSIGNMENT_TEMP_LOCAL "__ctoil_assign_tmp"
#define EMIT_IL_VARARGS_PARAM_NAME "__ctoil_varargs"
#define EMIT_IL_VARARGS_STATE_NAME "CToilVarArgs"
#define EMIT_IL_VARARGS_STATE_TYPE "class CToilVarArgs"
#define EMIT_IL_PAL_NAME "PALIL"
#define EMIT_IL_STRING_DEST_NONE    0
#define EMIT_IL_STRING_DEST_DEFAULT 1
#define EMIT_IL_STRING_DEST_MODIFY  2
#define EMIT_IL_STRING_DEST_FORMAT  3
#define EMIT_IL_PAL_SCAN_LINE_CAPACITY 1024
#define EMIT_IL_PAL_TYPE_NAME_CAPACITY 128
#define EMIT_IL_PAL_PARAMETER_TEXT_CAPACITY 256
#define EMIT_IL_PAL_PARAMETER_LIST_CAPACITY 512
#define EMIT_IL_PAL_PARAMETER_NAME_CAPACITY 64
#define EMIT_IL_PAL_FALLBACK_NAME_CAPACITY 32
#define EMIT_IL_PAL_NAME_PATTERN_CAPACITY 256
#define EMIT_IL_DIAGNOSTIC_LINE_CAPACITY 512
static char emitted_global_field_names[512][128];
static int emitted_global_field_count = 0;
static char emit_il_warned_inference_keys[128][96] = { 0 };
static int emit_il_warned_inference_count = 0;
static char enum_value_names[4096][128];
static int enum_value_values[4096];
static int enum_value_count = 0;
static int emit_il_locals_count = 0;
static int emit_il_locals_max_array_dimension = 0;
static int emit_il_pal_call_error = 0;
static int emit_il_fn_call_member_chain = 0;
static int emit_il_var_is_simple_assignment = 0;
static int emit_il_var_is_assignment = 0;
static int emit_il_var_continue_member_chain = 0;
static int emit_il_var_early_return = 0;
static il_typeinfo* emit_il_var_implicit_target_type = NULL;
static char emit_il_var_implicit_class_name[128] = {0};
static char emit_il_var_implicit_target_name[128] = {0};
static char emit_il_var_class_name[128] = {0};
static il_typeinfo* emit_il_var_result = NULL;
static int emit_il_label_counter = 0;
static int emit_il_string_dest_temp_counter = 0;
static emit_il_stack shadow_stack = {0};
static emit_il_ctx g_emit_ctx = {0};

static il_typeinfo* emit_il_get_or_register_type(
    il_typeinfo_collection* globals,
    const char* il_type_name,
    const char* c_type_name);
static il_typeinfo* emit_il_lookup_pal_function_type(
    const char* function_name,
    il_typeinfo_collection* globals);
static int emit_il_lookup_pal_string_dest_mode(const char* function_name);
const char* emit_source_il_get_pal_path(void);

static int emit_il_try_pal_signature_return_name(
    const char* function_name,
    char* return_type_name,
    size_t return_type_name_size) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    const char* method_prefix = ".method public hidebysig static ";
    size_t method_prefix_length = strlen(".method public hidebysig static ");

    if (pal_path == NULL || pal_path[0] == '\0') {
        pal_path = "src\\PALIL\\il_pal.il";
    }

    if (function_name == NULL || function_name[0] == '\0' ||
        return_type_name == NULL || return_type_name_size == 0 ||
        pal_path == NULL) {
        return 0;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return 0;
    }

    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        const char* signature = strstr(line, method_prefix);
        size_t sig_len = 0;
        size_t param_idx = 0;
        size_t method_start_idx = 0;
        size_t return_end_idx = 0;
        size_t copy_length = 0;
        size_t i = 0;
        size_t function_name_length = 0;
        int found_paren = 0;

        if (signature == NULL) {
            continue;
        }

        sig_len = strlen(signature);
        for (i = method_prefix_length; i < sig_len; i++) {
            if (signature[i] == '(') {
                param_idx = i;
                found_paren = 1;
                break;
            }
        }
        if (found_paren == 0) {
            continue;
        }

        method_start_idx = param_idx;
        while (method_start_idx > method_prefix_length &&
               signature[method_start_idx - 1] != ' ' &&
               signature[method_start_idx - 1] != '\t') {
            method_start_idx--;
        }

        function_name_length = strlen(function_name);
        if (param_idx <= method_start_idx ||
            param_idx - method_start_idx != function_name_length) {
            continue;
        }
        for (i = 0; i < function_name_length; i++) {
            if (signature[method_start_idx + i] != function_name[i]) {
                break;
            }
        }
        if (i != function_name_length) {
            continue;
        }

        return_end_idx = method_start_idx;
        while (return_end_idx > method_prefix_length &&
               (signature[return_end_idx - 1] == ' ' || signature[return_end_idx - 1] == '\t')) {
            return_end_idx--;
        }

        if (return_end_idx <= method_prefix_length) {
            continue;
        }

        copy_length = return_end_idx - method_prefix_length;
        if (copy_length >= return_type_name_size) {
            copy_length = return_type_name_size - 1;
        }
        for (i = 0; i < copy_length; i++) {
            return_type_name[i] = signature[method_prefix_length + i];
        }
        return_type_name[copy_length] = '\0';
        fclose(pal_file);
        return 1;
    }

    fclose(pal_file);
    return 0;
}

static int emit_il_append_signature_buffer(char* dest, size_t dest_size, char* text) {
    size_t dest_index = 0;
    size_t text_index = 0;

    if (dest == NULL || dest_size == 0 || text == NULL) {
        return 0;
    }

    while (dest_index < dest_size && ((dest[dest_index]) & 0xff) != 0) {
        dest_index++;
    }
    if (dest_index >= dest_size) {
        return 0;
    }

    while (((text[text_index]) & 0xff) != 0) {
        if (dest_index + 1 >= dest_size) {
            return 0;
        }
        dest[dest_index] = text[text_index];
        dest_index++;
        text_index++;
    }
    dest[dest_index] = '\0';
    return 1;
}

static int emit_il_append_signature_text(char* dest, size_t dest_size, const char* text) {
    size_t dest_index = 0;
    size_t text_index = 0;
    size_t text_length = 0;

    if (dest == NULL || dest_size == 0 || text == NULL) {
        return 0;
    }

    dest_index = strlen(dest);
    if (dest_index >= dest_size) {
        return 0;
    }

    text_length = strlen(text);
    while (text_index < text_length) {
        if (dest_index + 1 >= dest_size) {
            return 0;
        }
        dest[dest_index] = text[text_index];
        dest_index++;
        text_index++;
    }
    dest[dest_index] = '\0';
    return 1;
}

static int emit_il_build_method_call_signature(
    char* dest,
    size_t dest_size,
    char* return_type_name,
    const char* target_name,
    const char* function_name,
    char* param_types) {
    char pal_return_type_name[EMIT_IL_PAL_TYPE_NAME_CAPACITY] = { 0 };
    char effective_return_type_name[EMIT_IL_PAL_TYPE_NAME_CAPACITY] = { 0 };

    if (dest == NULL || dest_size == 0) {
        return 0;
    }

    if (emit_il_try_pal_signature_return_name(function_name, pal_return_type_name, EMIT_IL_PAL_TYPE_NAME_CAPACITY) == 1) {
        strcpy_s(effective_return_type_name, EMIT_IL_PAL_TYPE_NAME_CAPACITY, pal_return_type_name);
    }
    else if (return_type_name != NULL) {
        strcpy_s(effective_return_type_name, EMIT_IL_PAL_TYPE_NAME_CAPACITY, return_type_name);
    }

    dest[0] = '\0';
    return
        emit_il_append_signature_buffer(dest, dest_size, effective_return_type_name) == 1 &&
        emit_il_append_signature_text(dest, dest_size, " ") == 1 &&
        emit_il_append_signature_text(dest, dest_size, target_name) == 1 &&
        emit_il_append_signature_text(dest, dest_size, "::") == 1 &&
        emit_il_append_signature_text(dest, dest_size, function_name) == 1 &&
        emit_il_append_signature_text(dest, dest_size, "(") == 1 &&
        emit_il_append_signature_buffer(dest, dest_size, param_types) == 1 &&
        emit_il_append_signature_text(dest, dest_size, ")") == 1;
}

static int emit_il_build_delegate_invoke_signature(
    char* dest,
    size_t dest_size,
    char* return_type_name,
    char* delegate_type_name,
    char* param_types) {
    if (dest == NULL || dest_size == 0) {
        return 0;
    }

    dest[0] = '\0';
    return
        emit_il_append_signature_text(dest, dest_size, "instance ") == 1 &&
        emit_il_append_signature_buffer(dest, dest_size, return_type_name) == 1 &&
        emit_il_append_signature_text(dest, dest_size, " ") == 1 &&
        emit_il_append_signature_buffer(dest, dest_size, delegate_type_name) == 1 &&
        emit_il_append_signature_text(dest, dest_size, "::Invoke(") == 1 &&
        emit_il_append_signature_buffer(dest, dest_size, param_types) == 1 &&
        emit_il_append_signature_text(dest, dest_size, ")") == 1;
}

// forward declarations for functions used before defined
int emit_il_conversion(il_typeinfo_attributes attributes);
int emit_il_store(char* variable_name, int modifier, il_typeinfo* type_info, char* field_class_name);
int emit_il_method_header(char* return_type, char* name, char* params);
int emit_il_method_footer(char* name, int include_ret);
int emit_il_method_locals(list* basic_blocks, il_typeinfo_collection* locals, il_typeinfo_collection* globals);
int emit_il_basic_blocks(list* basic_blocks, il_typeinfo* parent_type_info, il_typeinfo_collection* locals, il_typeinfo_collection* globals);
static int emit_il_default_return(il_typeinfo* type_info);



void emit_source_il_set_pal_path(const char* path) {
    if (path == NULL || path[0] == '\0') {
        emit_il_pal_file_path[0] = '\0';
        return;
    }

    strcpy_s(emit_il_pal_file_path, sizeof(emit_il_pal_file_path), path);
}

const char* emit_source_il_get_pal_path(void) {
    return emit_il_pal_file_path[0] != '\0' ? emit_il_pal_file_path : NULL;
}

void emit_source_il_set_strict_unsupported(int enabled) {
    emit_il_strict_unsupported = enabled != 0 ? 1 : 0;
}

int emit_source_il_get_strict_unsupported(void) {
    return emit_il_strict_unsupported;
}

void emit_source_il_set_object_mode(int enabled) {
    emit_il_object_mode = enabled != 0 ? 1 : 0;
}

int emit_source_il_get_object_mode(void) {
    return emit_il_object_mode;
}

static const char* emit_il_leaf_name(const char* name) {
    const char* leaf = name;

    if (name == NULL) {
        return NULL;
    }

    for (size_t i = 0; name[i] != '\0'; i++) {
        if (name[i] == '\\' || name[i] == '/' || name[i] == ':') {
            leaf = name + i + 1;
        }
    }

    return leaf;
}

static unsigned int emit_il_hash_text(const char* text) {
    unsigned int hash = 2166136261u;

    if (text == NULL) {
        return 0;
    }

    for (size_t i = 0; text[i] != '\0'; i++) {
        hash ^= text[i];
        hash *= 16777619u;
    }

    return hash;
}

static void emit_il_format_hash_suffix(char* output, size_t output_size, unsigned int hash) {
    const char* digits = "0123456789ABCDEF";

    if (output == NULL || output_size < 10) {
        return;
    }

    output[0] = '_';
    for (int i = 0; i < 8; i++) {
        int shift = (7 - i) * 4;
        unsigned int nibble = (hash >> shift) & 0xFu;
        output[i + 1] = digits[nibble];
    }
    output[9] = '\0';
}

void emit_source_il_set_module_name(const char* name) {
    const char* leaf_name = NULL;
    char hash_suffix[16] = { 0 };
    size_t write_index = 0;
    size_t i = 0;
    int needs_hash_suffix = 0;

    emit_il_module_name[0] = '\0';
    if (name == NULL) {
        return;
    }

    leaf_name = emit_il_leaf_name(name);
    if (leaf_name == NULL || leaf_name[0] == '\0') {
        leaf_name = "module";
    }
    needs_hash_suffix = strcmp(leaf_name, name) != 0 ? 1 : 0;

    for (i = 0; leaf_name[i] != '\0' && write_index + 1 < sizeof(emit_il_module_name); i++) {
        char ch = leaf_name[i];
        if ((ch >= 'a' && ch <= 'z') ||
            (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9')) {
            emit_il_module_name[write_index++] = (char)ch;
        }
        else {
            emit_il_module_name[write_index++] = '_';
        }
    }

    if (needs_hash_suffix != 0) {
        emit_il_format_hash_suffix(hash_suffix, sizeof(hash_suffix), emit_il_hash_text(name));
        for (i = 0; hash_suffix[i] != '\0' && write_index + 1 < sizeof(emit_il_module_name); i++) {
            emit_il_module_name[write_index++] = hash_suffix[i];
        }
    }

    emit_il_module_name[write_index] = '\0';
    if (emit_il_module_name[0] == '\0') {
        strcpy_s(emit_il_module_name, sizeof(emit_il_module_name), "module");
    }
}

const char* emit_source_il_get_module_name(void) {
    return emit_il_module_name[0] != '\0' ? emit_il_module_name : NULL;
}

static void emit_il_comment(const char* format, ...) {
    FILE* output = emit_output != NULL ? emit_output : stdout;
    va_list args;

    if (output == NULL || format == NULL) {
        return;
    }

    fputs("    // ", output);
    va_start(args, format);
    vfprintf(output, format, args);
    va_end(args);
    fputc('\n', output);
}

static void emit_il_object_section(const char* section_name) {
    if (emit_source_il_get_object_mode() == 0 || section_name == NULL || section_name[0] == '\0') {
        return;
    }

    fprintf(emit_output, "; ctio-section: %s\n", section_name);
}

static const char* emit_il_object_init_name(void) {
    static char buffer[320] = { 0 };
    const char* module_name = emit_source_il_get_module_name();

    sprintf_s(buffer, sizeof(buffer), "__ctio_init_%s", module_name != NULL ? module_name : "module");
    return buffer;
}

static const char* emit_il_storage_name(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return "value";
    }

    switch (type_info->kind) {
    case il_typeinfo_kind_arg:
        return "argument";
    case il_typeinfo_kind_local:
        return "local";
    case il_typeinfo_kind_field:
        return "field";
    case il_typeinfo_kind_global:
        return "global";
    default:
        return "value";
    }
}

static void reset_emitted_global_fields(void) {
    emitted_global_field_count = 0;
}

static int global_field_has_been_emitted(const char* name) {
    if (name == NULL || name[0] == '\0') {
        return 0;
    }

    for (int i = 0; i < emitted_global_field_count; i++) {
        if (strcmp(emitted_global_field_names[i], name) == 0) {
            return 1;
        }
    }

    return 0;
}

static void remember_emitted_global_field(const char* name) {
    if (name == NULL || name[0] == '\0' || emitted_global_field_count >= 512) {
        return;
    }

    strcpy_s(emitted_global_field_names[emitted_global_field_count],
        sizeof(emitted_global_field_names[emitted_global_field_count]),
        name);
    emitted_global_field_count++;
}

static int is_member_access_operator(const char* op) {
    return op != NULL && (strcmp(op, ".") == 0 || strcmp(op, "->") == 0);
}

static int member_access_depth(expression_def* expr) {
    int depth = 0;
    expression_def* cursor = expr;

    while (cursor != NULL && cursor->operator != NULL && is_member_access_operator(cursor->operator)) {
        depth++;
        cursor = cursor->right;
    }

    return depth;
}

static int expression_contains_member_access(expression_def* expr) {
    if (expr == NULL) {
        return 0;
    }

    if (is_member_access_operator(expr->operator)) {
        return 1;
    }

    return expression_contains_member_access(expr->left) ||
        expression_contains_member_access(expr->right);
}

static int expression_has_addressable_storage_root(expression_def* expr) {
    if (expr == NULL) {
        return 0;
    }

    if (expr->kind == expression_kind_variable) {
        return 1;
    }

    return expression_has_addressable_storage_root(expr->left);
}

static const char* emit_il_find_for_increment_label(list* loop_body) {
    if (loop_body == NULL) {
        return NULL;
    }

    for (int i = 0; i < loop_body->length; i++) {
        basic_block* block = (basic_block*)list_get(loop_body, i);
        if (block == NULL ||
            block->kind != basic_block_kind_goto_destination ||
            block->goto_label == NULL) {
            continue;
        }

        if (strncmp(block->goto_label, "for_inc_", 8) == 0) {
            return block->goto_label;
        }
    }

    return NULL;
}

static int expression_targets_member_of_type(expression_def* expr, il_typeinfo* owner_type_info) {
    if (expr == NULL || owner_type_info == NULL) {
        return 0;
    }

    if (expr->operand != NULL &&
        expr->operand[0] != '\0' &&
        il_typeinfo_lookup_child(owner_type_info, expr->operand) != NULL) {
        return 1;
    }

    return expression_targets_member_of_type(expr->left, owner_type_info) ||
        expression_targets_member_of_type(expr->right, owner_type_info);
}

static il_typeinfo* expression_find_member_of_type(expression_def* expr, il_typeinfo* owner_type_info) {
    il_typeinfo* child = NULL;

    if (expr == NULL || owner_type_info == NULL) {
        return NULL;
    }

    if (expr->operand != NULL && expr->operand[0] != '\0') {
        child = il_typeinfo_lookup_child(owner_type_info, expr->operand);
        if (child != NULL) {
            return child;
        }
    }

    child = expression_find_member_of_type(expr->left, owner_type_info);
    if (child != NULL) {
        return child;
    }

    return expression_find_member_of_type(expr->right, owner_type_info);
}

static int is_managed_reference_type(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    return (type_info->attributes & (il_typeinfo_attributes_class |
                                     il_typeinfo_attributes_delegate |
                                     il_typeinfo_attributes_string |
                                     il_typeinfo_attributes_array)) != 0;
}

static int is_numeric_value_type(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    return (type_info->attributes & (il_typeinfo_attributes_native_int |
                                     il_typeinfo_attributes_real |
                                     il_typeinfo_attributes_8bits |
                                     il_typeinfo_attributes_16bits |
                                     il_typeinfo_attributes_32bits |
                                     il_typeinfo_attributes_64bits |
                                     il_typeinfo_attributes_char)) != 0;
}

static int is_string_slice_type(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    return (type_info->attributes & il_typeinfo_attributes_string) != 0;
}

static int is_char_buffer_array_type(il_typeinfo* type_info) {
    if (type_info == NULL || (type_info->attributes & il_typeinfo_attributes_array) == 0) {
        return 0;
    }

    return strcmp(type_info->use_type_name, "char[]") == 0;
}

static int emit_il_same_effective_type(il_typeinfo* left, il_typeinfo* right) {
    if (left == NULL || right == NULL) {
        return 0;
    }

    return strcmp(left->use_type_name, right->use_type_name) == 0 &&
           strcmp(left->short_type_name, right->short_type_name) == 0;
}

static int emit_il_should_warn_inference_once(int kind, const char* operand) {
    char key[96] = { 0 };

    sprintf_s(key, sizeof(key), "%d:%s", (int)kind, operand != NULL ? operand : "<null>");
    for (int i = 0; i < emit_il_warned_inference_count; i++) {
        if (strcmp(emit_il_warned_inference_keys[i], key) == 0) {
            return 0;
        }
    }

    if (emit_il_warned_inference_count < (int)(sizeof(emit_il_warned_inference_keys) / sizeof(emit_il_warned_inference_keys[0]))) {
        strcpy_s(
            emit_il_warned_inference_keys[emit_il_warned_inference_count],
            sizeof(emit_il_warned_inference_keys[emit_il_warned_inference_count]),
            key);
        emit_il_warned_inference_count++;
    }

    return 1;
}

static il_typeinfo* emit_il_lookup_unique_field_type(
    il_typeinfo_collection* types,
    const char* field_name) {
    il_typeinfo* match = NULL;

    if (types == NULL || field_name == NULL || field_name[0] == '\0') {
        return NULL;
    }

    for (int i = 0; i < types->type_infos->length; i++) {
        il_typeinfo* owner = (il_typeinfo*)types->type_infos->values[i];
        il_typeinfo* child = NULL;

        if (owner == NULL || owner->children == NULL) {
            continue;
        }

        child = il_typeinfo_lookup_child(owner, (char*)field_name);
        if (child == NULL || child->kind != il_typeinfo_kind_field) {
            continue;
        }

        if (match != NULL &&
            match != child &&
            emit_il_same_effective_type(match, child) == 0) {
            return NULL;
        }

        match = child;
    }

    return match;
}

static int is_nul_terminator_assignment_value(expression_def* expression) {
    if (expression == NULL) {
        return 0;
    }

    if (expression->kind == expression_kind_constant_character && expression->operand != NULL) {
        return char_to_numeric(expression->operand) == 0;
    }

    if (expression->kind == expression_kind_constant_number &&
        expression->operand != NULL &&
        expression->left == NULL &&
        expression->right == NULL) {
        return string_to_numeric(expression->operand) == 0;
    }

    return 0;
}

// Check if an expression is a compile-time evaluable constant.
static int is_constant_expression(expression_def* expr) {
    if (expr == NULL) return 0;
    if (expr->kind == expression_kind_constant_number && expr->operand != NULL) {
        if (expr->operator == NULL) return 1;
        return expr->right != NULL && is_constant_expression(expr->right);
    }
    if (expr->kind == expression_kind_operator && expr->operator != NULL) {
        return expr->left != NULL && expr->right != NULL &&
               is_constant_expression(expr->left) && is_constant_expression(expr->right);
    }
    if (expr->kind == expression_kind_constant_character && expr->operand != NULL) {
        return 1;
    }
    return 0;
}

// Evaluate a constant expression tree to a numeric value.
// Caller must verify is_constant_expression() first.
static long long evaluate_constant_expression(expression_def* expr) {
    if (expr == NULL) return 0;

    // Simple numeric constant
    if (expr->kind == expression_kind_constant_number && expr->operand != NULL) {
        if (expr->operator == NULL) {
            return string_to_numeric(expr->operand);
        }
        long long left_val = string_to_numeric(expr->operand);
        long long right_val = expr->right != NULL ? evaluate_constant_expression(expr->right) : 0;
        if (strcmp(expr->operator, "<<") == 0) return left_val << (int)right_val;
        if (strcmp(expr->operator, ">>") == 0) return left_val >> (int)right_val;
        if (strcmp(expr->operator, "|") == 0) return left_val | right_val;
        if (strcmp(expr->operator, "&") == 0) return left_val & right_val;
        if (strcmp(expr->operator, "^") == 0) return left_val ^ right_val;
        if (strcmp(expr->operator, "+") == 0) return left_val + right_val;
        if (strcmp(expr->operator, "-") == 0) return left_val - right_val;
        if (strcmp(expr->operator, "*") == 0) return left_val * right_val;
        if (strcmp(expr->operator, "/") == 0) return right_val != 0 ? left_val / right_val : 0;
        if (strcmp(expr->operator, "%") == 0) return right_val != 0 ? left_val % right_val : 0;
        return 0;
    }

    // Operator node (kind == expression_kind_operator): left op right
    if (expr->kind == expression_kind_operator && expr->operator != NULL) {
        long long left_val = expr->left != NULL ? evaluate_constant_expression(expr->left) : 0;
        long long right_val = expr->right != NULL ? evaluate_constant_expression(expr->right) : 0;
        if (strcmp(expr->operator, "<<") == 0) return left_val << (int)right_val;
        if (strcmp(expr->operator, ">>") == 0) return left_val >> (int)right_val;
        if (strcmp(expr->operator, "|") == 0) return left_val | right_val;
        if (strcmp(expr->operator, "&") == 0) return left_val & right_val;
        if (strcmp(expr->operator, "^") == 0) return left_val ^ right_val;
        if (strcmp(expr->operator, "+") == 0) return left_val + right_val;
        if (strcmp(expr->operator, "-") == 0) return left_val - right_val;
        if (strcmp(expr->operator, "*") == 0) return left_val * right_val;
        if (strcmp(expr->operator, "/") == 0) return right_val != 0 ? left_val / right_val : 0;
        if (strcmp(expr->operator, "%") == 0) return right_val != 0 ? left_val % right_val : 0;
        return 0;
    }

    // Character constant
    if (expr->kind == expression_kind_constant_character && expr->operand != NULL) {
        return (long long)char_to_numeric(expr->operand);
    }

    return 0;
}

static int emit_il_can_model_string_pointer_operator(
    const char* operator,
    il_typeinfo* left_type_info,
    il_typeinfo* right_type_info) {
    if (operator == NULL) {
        return 0;
    }

    if (strcmp(operator, "+") == 0 || strcmp(operator, "+=") == 0) {
        return is_string_slice_type(left_type_info) && is_numeric_value_type(right_type_info);
    }
    if (strcmp(operator, "-") == 0 || strcmp(operator, "-=") == 0) {
        return is_string_slice_type(left_type_info) && is_string_slice_type(right_type_info);
    }
    if (strcmp(operator, "<") == 0 ||
        strcmp(operator, "<=") == 0 ||
        strcmp(operator, ">") == 0 ||
        strcmp(operator, ">=") == 0) {
        return is_string_slice_type(left_type_info) && is_string_slice_type(right_type_info);
    }

    return 0;
}

static int emit_il_try_string_pointer_operator(
    const char* operator,
    il_typeinfo* left_type_info,
    il_typeinfo* right_type_info,
    il_typeinfo_collection* globals,
    il_typeinfo** result_type_info) {
    il_typeinfo* int_type_info = NULL;

    *result_type_info = NULL;
    if (emit_il_can_model_string_pointer_operator(operator, left_type_info, right_type_info) == 0) {
        return 0;
    }

    if (strcmp(operator, "+") == 0 || strcmp(operator, "+=") == 0) {
        emit_il_comment("advance the managed string slice by the requested offset");
        if (emit_il_conversion(il_typeinfo_attributes_32bits) != 1) {
            fprintf(stderr, "err: failed to convert the string slice offset to int32\n");
            return -1;
        }
        emit_op_call(&g_emit_ctx, "instance string [mscorlib]System.String::Substring(int32)");
        *result_type_info = left_type_info;
        return 1;
    }

    int_type_info = emit_il_get_or_register_type(globals, "int32", "int32");
    if (int_type_info == NULL) {
        fprintf(stderr, "err: failed to resolve int32 type info for string pointer-style operation\n");
        return -1;
    }

    if (strcmp(operator, "-") == 0 || strcmp(operator, "-=") == 0) {
        emit_il_comment("compute the character distance between two slices of the same managed string");
        emit_op_stloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
        emit_op_call(&g_emit_ctx, "instance int32 [mscorlib]System.String::get_Length()");
        emit_op_neg(&g_emit_ctx);
        emit_op_ldloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
        emit_op_castclass(&g_emit_ctx, "[mscorlib]System.String");
        emit_op_call(&g_emit_ctx, "instance int32 [mscorlib]System.String::get_Length()");
        emit_op_add(&g_emit_ctx);
        *result_type_info = int_type_info;
        return 1;
    }

    emit_il_comment("compare two slices within the same managed string by their remaining length");
    emit_op_stloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
    emit_op_call(&g_emit_ctx, "instance int32 [mscorlib]System.String::get_Length()");
    emit_op_ldloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
    emit_op_castclass(&g_emit_ctx, "[mscorlib]System.String");
    emit_op_call(&g_emit_ctx, "instance int32 [mscorlib]System.String::get_Length()");

    if (strcmp(operator, "<") == 0) {
        emit_op_cgt(&g_emit_ctx);
    }
    else if (strcmp(operator, "<=") == 0) {
        emit_op_clt(&g_emit_ctx);
        emit_op_ldc_i4(&g_emit_ctx, 0);
        emit_op_ceq(&g_emit_ctx);
    }
    else if (strcmp(operator, ">") == 0) {
        emit_op_clt(&g_emit_ctx);
    }
    else if (strcmp(operator, ">=") == 0) {
        emit_op_cgt(&g_emit_ctx);
        emit_op_ldc_i4(&g_emit_ctx, 0);
        emit_op_ceq(&g_emit_ctx);
    }
    else {
        return 0;
    }

    *result_type_info = int_type_info;
    return 1;
}

static int is_managed_varargs_state_type(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    return strcmp(type_info->owner_name, EMIT_IL_VARARGS_STATE_NAME) == 0 ||
        strcmp(type_info->use_type_name, EMIT_IL_VARARGS_STATE_TYPE) == 0;
}

static int typeinfo_has_managed_varargs(il_typeinfo* type_info) {
    il_typeinfo* last_child = NULL;

    if (type_info == NULL || type_info->children == NULL || type_info->children->length == 0) {
        return 0;
    }

    last_child = list_get(type_info->children, type_info->children->length - 1);
    if (last_child == NULL) {
        return 0;
    }

    return strcmp(last_child->owner_name, EMIT_IL_VARARGS_PARAM_NAME) == 0;
}

static int emit_il_box_argument_for_varargs(il_typeinfo* argument_type_info) {
    if (argument_type_info == NULL) {
        return 0;
    }

    if ((argument_type_info->attributes & il_typeinfo_attributes_void) != 0) {
        fprintf(stderr, "err: void expressions cannot be captured in managed varargs\n");
        return 0;
    }

    if ((argument_type_info->attributes & il_typeinfo_attributes_native_int) != 0 &&
        is_managed_reference_type(argument_type_info) == 0) {
        fprintf(stderr, "err: native-pointer varargs arguments are not yet supported in IL\n");
        return 0;
    }

    if ((argument_type_info->attributes & il_typeinfo_attributes_array) != 0 &&
        (argument_type_info->attributes & il_typeinfo_attributes_char) != 0) {
        char call_sig[256];
        snprintf(call_sig, sizeof(call_sig), "string %s::char_buffer_to_string(char[])", EMIT_IL_PAL_NAME);
        emit_op_call(&g_emit_ctx, call_sig);
        return 1;
    }

    if (is_managed_reference_type(argument_type_info) != 0 ||
        is_managed_varargs_state_type(argument_type_info) != 0) {
        return 1;
    }

    if ((argument_type_info->attributes & il_typeinfo_attributes_real) != 0 &&
        (argument_type_info->attributes & il_typeinfo_attributes_64bits) == 0) {
        emit_il_conversion(il_typeinfo_attributes_real | il_typeinfo_attributes_64bits);
        emit_op_box(&g_emit_ctx, "float64");
        return 1;
    }

    if ((argument_type_info->attributes & (il_typeinfo_attributes_char |
                                           il_typeinfo_attributes_8bits |
                                           il_typeinfo_attributes_16bits)) != 0 &&
        (argument_type_info->attributes & il_typeinfo_attributes_real) == 0) {
        emit_il_conversion(il_typeinfo_attributes_32bits);
        emit_op_box(&g_emit_ctx, "int32");
        return 1;
    }

    emit_op_box(&g_emit_ctx, argument_type_info->use_type_name);
    return 1;
}

static il_typeinfo* infer_managed_varargs_argument_type(expression_def* expression, il_typeinfo_collection* globals) {
    if (expression == NULL) {
        return NULL;
    }

    if (expression->kind == expression_kind_constant_string) {
        return il_typeinfo_lookup(globals, "string");
    }

    if (expression->kind == expression_kind_constant_character) {
        return il_typeinfo_lookup(globals, "char");
    }

    if (expression->kind == expression_kind_constant_number) {
        if (expression->operand != NULL && strstr(expression->operand, ".") != NULL) {
            return il_typeinfo_lookup(globals, "float64");
        }

        return il_typeinfo_lookup(globals, "int32");
    }

    return NULL;
}

static int emit_il_has_user_main(list* all_functions) {
    if (all_functions == NULL) {
        return 0;
    }

    for (int i = 0; i < all_functions->length; i++) {
        function_def* function = (function_def*)all_functions->values[i];
        if (function == NULL || function->name == NULL) {
            continue;
        }
        if (function->kind == function_kind_pointer) {
            continue;
        }
        if ((function->kind & function_kind_with_body) == 0) {
            continue;
        }
        if (strcmp(function->name, "main") == 0) {
            return 1;
        }
    }

    return 0;
}

static void emit_il_varargs_support_type(void) {
    fprintf(emit_output, ".class private auto ansi beforefieldinit %s extends [mscorlib]System.Object {\n", EMIT_IL_VARARGS_STATE_NAME);
    fprintf(emit_output, "  .field public object[] values\n");
    fprintf(emit_output, "  .field public int32 index\n");
    fprintf(emit_output, "  .method public hidebysig specialname rtspecialname instance void .ctor() cil managed {\n");
    emit_op_ldarg(&g_emit_ctx, "0");
    emit_op_call(&g_emit_ctx, "instance void [mscorlib]System.Object::.ctor()");
    emit_op_ret(&g_emit_ctx);
    fprintf(emit_output, "  }\n");
    fprintf(emit_output, "}\n\n");
}

static const char* emit_il_call_target_name(
    const char* function_name,
    il_typeinfo* function_type_info,
    il_typeinfo_collection* globals) {
    il_typeinfo* pal_function_type_info = NULL;

    if (function_type_info == NULL) {
        return "Global";
    }

    if ((function_type_info->attributes & il_typeinfo_attributes_has_body) != 0) {
        return "Global";
    }

    if (function_name != NULL &&
        standard_lib_lookup_function(function_name) == standard_lib_function_format_varargs) {
        return EMIT_IL_PAL_NAME;
    }

    if (function_name != NULL && function_name[0] != '\0' && globals != NULL) {
        pal_function_type_info = emit_il_lookup_pal_function_type(function_name, globals);
        if (pal_function_type_info != NULL) {
            il_typeinfo_destroy(pal_function_type_info);
            return EMIT_IL_PAL_NAME;
        }
    }

    return "Global";
}

static const char* emit_il_signature_type_name(il_typeinfo* type_info, char buffer[], size_t buffer_size) {
    if (type_info == NULL) {
        return "void";
    }

    if (type_info->use_type_name == NULL || type_info->use_type_name[0] == '\0') {
        return "void";
    }

    // C enums are int32-backed valuetypes; PAL overloads use int32, not the
    // enum's valuetype name, so emit int32 in call signatures.
    if (type_info->attributes & il_typeinfo_attributes_enum) {
        return "int32";
    }

    if (strncmp(type_info->use_type_name, "class string", 12) == 0 ||
        strncmp(type_info->use_type_name, "class object", 12) == 0) {
        size_t j = 0;
        size_t src = 6;
        while (type_info->use_type_name[src] != '\0' && j < buffer_size - 1) {
            buffer[j] = type_info->use_type_name[src];
            j++;
            src++;
        }
        buffer[j] = '\0';
        return buffer;
    }

    return type_info->use_type_name;
}

static int emit_il_add_type_alias(il_typeinfo* type_info, const char* alias) {
    char* stored_alias = NULL;

    if (type_info == NULL || alias == NULL || alias[0] == '\0') {
        return 0;
    }
    if (strcmp(type_info->owner_name, alias) == 0) {
        return 1;
    }

    if (type_info->aliases != NULL) {
        for (int i = 0; i < type_info->aliases->length; i++) {
            char* existing_alias = (char*)type_info->aliases->values[i];
            if (existing_alias != NULL && strcmp(existing_alias, alias) == 0) {
                return 1;
            }
        }
    }
    else {
        type_info->aliases = list_create(2);
        if (type_info->aliases == NULL) {
            return 0;
        }
    }

    stored_alias = (char*)malloc(strlen(alias) + 1);
    if (stored_alias == NULL) {
        return 0;
    }

    strcpy_s(stored_alias, strlen(alias) + 1, alias);
    if (list_add(type_info->aliases, stored_alias) != 0) {
        free(stored_alias);
        return 0;
    }

    return 1;
}

static il_typeinfo* emit_il_get_or_register_type(
    il_typeinfo_collection* globals,
    const char* lookup_name,
    const char* parse_name) {
    il_typeinfo* type_info = NULL;
    const char* effective_parse_name = parse_name != NULL && parse_name[0] != '\0' ? parse_name : lookup_name;

    if (globals == NULL || lookup_name == NULL || lookup_name[0] == '\0') {
        return NULL;
    }

    type_info = il_typeinfo_lookup(globals, (char*)lookup_name);
    if (type_info != NULL) {
        return type_info;
    }

    if (effective_parse_name != NULL && strcmp(effective_parse_name, lookup_name) != 0) {
        type_info = il_typeinfo_lookup(globals, (char*)effective_parse_name);
        if (type_info != NULL) {
            emit_il_add_type_alias(type_info, lookup_name);
            return type_info;
        }
    }

    type_info = il_typeinfo_parse_il_typeinfo(NULL, (char*)effective_parse_name);
    if (type_info == NULL) {
        return NULL;
    }

    emit_il_add_type_alias(type_info, lookup_name);
    il_typeinfo_collection_add(globals, type_info);
    return type_info;
}

static int emit_il_is_space(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static int emit_il_find_text_index(const char* text, const char* needle) {
    if (text == NULL || needle == NULL || needle[0] == '\0') {
        return -1;
    }

    // Return an integer offset instead of a moved char* so self-emitted IL stays verifiable.
    for (int i = 0; text[i] != '\0'; i++) {
        int matched = 1;
        for (int j = 0; needle[j] != '\0'; j++) {
            if (text[i + j] == '\0' || text[i + j] != needle[j]) {
                matched = 0;
                break;
            }
        }
        if (matched != 0) {
            return i;
        }
    }

    return -1;
}

static il_typeinfo* emit_il_register_managed_class_type(
    il_typeinfo_collection* globals,
    const char* class_name) {
    il_typeinfo* type_info = NULL;

    if (globals == NULL || class_name == NULL || class_name[0] == '\0') {
        return NULL;
    }

    type_info = il_typeinfo_lookup(globals, (char*)class_name);
    if (type_info != NULL) {
        return type_info;
    }

    // PAL .class declarations need type-table entries before PAL method signatures are parsed.
    type_info = il_typeinfo_parse_il_typeinfo(NULL, "object");
    if (type_info == NULL) {
        return NULL;
    }

    strcpy_s(type_info->owner_name, sizeof(type_info->owner_name), class_name);
    strcpy_s(type_info->use_type_name, sizeof(type_info->use_type_name), "class ");
    strcat_s(type_info->use_type_name, sizeof(type_info->use_type_name), class_name);
    strcpy_s(type_info->def_type_name, sizeof(type_info->def_type_name), type_info->use_type_name);
    strcpy_s(type_info->short_type_name, sizeof(type_info->short_type_name), "ref");
    type_info->kind = il_typeinfo_kind_builtin;
    type_info->attributes |= il_typeinfo_attributes_class;

    emit_il_add_type_alias(type_info, class_name);
    il_typeinfo_collection_add(globals, type_info);
    return type_info;
}

static int emit_il_register_pal_class_types(il_typeinfo_collection* globals) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };

    if (globals == NULL) {
        return 0;
    }

    if (pal_path == NULL || pal_path[0] == '\0') {
        return 1;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return 1;
    }

    // Import managed PAL classes such as FILE so signature scans do not warn as unknown custom types.
    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        char class_name[128] = { 0 };
        int class_decl_index_int = emit_il_find_text_index(line, ".class");
        int extends_decl_index_int = emit_il_find_text_index(line, " extends ");
        size_t class_decl_index = 0;
        size_t extends_decl_index = 0;
        size_t class_start_index = 0;
        size_t class_end_index = 0;
        size_t class_name_length = 0;

        if (class_decl_index_int < 0 ||
            extends_decl_index_int < 0 ||
            extends_decl_index_int <= class_decl_index_int) {
            continue;
        }

        class_decl_index = (size_t)class_decl_index_int;
        extends_decl_index = (size_t)extends_decl_index_int;
        class_end_index = extends_decl_index;
        while (class_end_index > class_decl_index && emit_il_is_space(line[class_end_index - 1]) != 0) {
            class_end_index--;
        }

        class_start_index = class_end_index;
        while (class_start_index > class_decl_index && emit_il_is_space(line[class_start_index - 1]) == 0) {
            class_start_index--;
        }

        if (class_start_index >= class_end_index) {
            continue;
        }

        class_name_length = class_end_index - class_start_index;
        if (class_name_length >= sizeof(class_name)) {
            fclose(pal_file);
            return 0;
        }

        for (size_t i = 0; i < class_name_length; i++) {
            class_name[i] = line[class_start_index + i];
        }
        class_name[class_name_length] = '\0';

        if (emit_il_register_managed_class_type(globals, class_name) == NULL) {
            fclose(pal_file);
            return 0;
        }
    }

    fclose(pal_file);
    return 1;
}

static void emit_il_copy_trimmed_text_range(
    const char* text,
    size_t text_offset,
    size_t text_length,
    char buffer[],
    size_t buffer_size);

static int emit_il_text_slice_equals(
    const char* text,
    size_t text_offset,
    size_t text_length,
    const char* expected);

static il_typeinfo* emit_il_map_pal_return_type(
    il_typeinfo_collection* globals,
    const char* return_type_name) {
    char clean_type_name[128] = { 0 };

    if (globals == NULL || return_type_name == NULL || return_type_name[0] == '\0') {
        return NULL;
    }

    if (strcmp(return_type_name, "string") == 0) {
        return emit_il_get_or_register_type(globals, "string", "char*");
    }
    if (strncmp(return_type_name, "class ", 6) == 0) {
        slice_type_name_only(return_type_name, clean_type_name, sizeof(clean_type_name));
        if (clean_type_name[0] != '\0') {
            return emit_il_register_managed_class_type(globals, clean_type_name);
        }
    }
    if (strncmp(return_type_name, "valuetype ", 10) == 0) {
        slice_type_name_only(return_type_name, clean_type_name, sizeof(clean_type_name));
        if (clean_type_name[0] != '\0') {
            return emit_il_get_or_register_type(globals, clean_type_name, clean_type_name);
        }
    }

    return emit_il_get_or_register_type(globals, return_type_name, return_type_name);
}

static il_typeinfo* emit_il_lookup_pal_return_type(
    const char* function_name,
    il_typeinfo_collection* globals) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    const char* method_prefix = ".method public hidebysig static ";
    size_t method_prefix_length = strlen(".method public hidebysig static ");

    if (function_name == NULL || function_name[0] == '\0' || globals == NULL) {
        return NULL;
    }

    if (pal_path == NULL) {
        return NULL;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return NULL;
    }

    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        const char* signature = strstr(line, method_prefix);
        size_t sig_len = 0;
        size_t param_idx = 0;
        size_t method_start_idx = 0;
        size_t return_end_idx = 0;
        char return_type_name[EMIT_IL_PAL_TYPE_NAME_CAPACITY] = { 0 };
        char name_pattern[EMIT_IL_PAL_NAME_PATTERN_CAPACITY] = { 0 };
        size_t function_name_length = 0;
        int found_paren = 0;

        if (signature == NULL) {
            continue;
        }

        sig_len = strlen(signature);
        sprintf_s(name_pattern, EMIT_IL_PAL_NAME_PATTERN_CAPACITY, " %s(", function_name);
        if (strstr(line, name_pattern) == NULL) {
            continue;
        }

        {
            size_t si = 0;
            for (si = method_prefix_length; si < sig_len; si++) {
                if (signature[si] == '(') {
                    param_idx = si;
                    found_paren = 1;
                    break;
                }
            }
        }
        if (!found_paren) {
            continue;
        }

        method_start_idx = param_idx;
        while (method_start_idx > 0 && emit_il_is_space(signature[method_start_idx - 1]) == 0) {
            method_start_idx--;
        }

        function_name_length = strlen(function_name);
        if (param_idx - method_start_idx != function_name_length ||
            strstr(line, name_pattern) == NULL) {
            continue;
        }

        return_end_idx = method_start_idx;
        while (return_end_idx > method_prefix_length && emit_il_is_space(signature[return_end_idx - 1]) != 0) {
            return_end_idx--;
        }

        if (return_end_idx <= method_prefix_length ||
            return_end_idx - method_prefix_length >= EMIT_IL_PAL_TYPE_NAME_CAPACITY) {
            continue;
        }

        emit_il_copy_trimmed_text_range(
            signature,
            method_prefix_length,
            return_end_idx - method_prefix_length,
            return_type_name,
            EMIT_IL_PAL_TYPE_NAME_CAPACITY);
        fclose(pal_file);
        return emit_il_map_pal_return_type(globals, return_type_name);
    }

    fclose(pal_file);
    return NULL;
}

// Scans the PAL IL file for @string-dest annotations.
// Returns the string-dest mode (EMIT_IL_STRING_DEST_*) for the given function
// if the PAL has a char[]-first-param overload with the annotation.
static int emit_il_lookup_pal_string_dest_mode(const char* function_name) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    int pending_mode = 0;

    if (function_name == NULL || function_name[0] == '\0' || pal_path == NULL) {
        return 0;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return 0;
    }

    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        const char* annotation = strstr(line, "@string-dest:");
        if (annotation != NULL) {
            annotation += strlen("@string-dest:");
            while (*annotation == ' ') annotation++;
            if (strncmp(annotation, "default", 7) == 0) pending_mode = 1;
            else if (strncmp(annotation, "modify", 6) == 0) pending_mode = 2;
            else if (strncmp(annotation, "format", 6) == 0) pending_mode = 3;
            continue;
        }

        if (pending_mode != 0) {
            const char* signature = strstr(line, ".method");
            if (signature != NULL) {
                char name_pattern[256] = { 0 };
                sprintf_s(name_pattern, sizeof(name_pattern), " %s(", function_name);
                if (strstr(line, name_pattern) != NULL && strstr(line, "(char[]") != NULL) {
                    fclose(pal_file);
                    return pending_mode;
                }
                pending_mode = 0;
            }
        }
    }

    fclose(pal_file);
    return 0;
}

static il_typeinfo* resolve_owner_type_info(il_typeinfo_collection* globals, il_typeinfo* type_info) {
    char clean_type_name[128] = { 0 };
    il_typeinfo* resolved_type_info = NULL;
    int skip_prefix = 0;

    if (type_info == NULL || globals == NULL) {
        return type_info;
    }

    if (type_info->children != NULL) {
        return type_info;
    }

    if (type_info->use_type_name == NULL) {
        return type_info;
    }

    if (strncmp(type_info->use_type_name, "class ", 6) == 0) {
        skip_prefix = 6;
    }
    else if (strncmp(type_info->use_type_name, "valuetype ", 10) == 0) {
        skip_prefix = 10;
    }

    strcpy_s(clean_type_name, sizeof(clean_type_name), type_info->use_type_name);
    if (skip_prefix > 0) {
        size_t j = 0;
        size_t src = (size_t)skip_prefix;
        while (clean_type_name[src] != '\0' && j < sizeof(clean_type_name) - 1) {
            clean_type_name[j] = clean_type_name[src];
            j++;
            src++;
        }
        clean_type_name[j] = '\0';
    }
    // Strip trailing '&' for byref types so the inner reference type is resolved
    {
        size_t len = strlen(clean_type_name);
        if (len > 0 && clean_type_name[len - 1] == '&') {
            clean_type_name[len - 1] = '\0';
        }
    }
    resolved_type_info = il_typeinfo_lookup(globals, clean_type_name);
    return resolved_type_info != NULL ? resolved_type_info : type_info;
}

static il_typeinfo* resolve_assignment_owner_type_info(
    expression_def* expr,
    il_typeinfo* hint_type_info,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    il_typeinfo* owner_type_info = resolve_owner_type_info(globals, hint_type_info);

    if (owner_type_info != NULL && owner_type_info->children != NULL) {
        return owner_type_info;
    }

    if (expr == NULL) {
        return owner_type_info;
    }

    if (expr->left != NULL) {
        il_typeinfo* left_owner_type_info = resolve_assignment_owner_type_info(
            expr->left,
            NULL,
            locals,
            globals);
        if (left_owner_type_info != NULL && left_owner_type_info->children != NULL) {
            return left_owner_type_info;
        }
    }

    if (expr->operand != NULL && expr->operand[0] != '\0') {
        il_typeinfo* expr_type_info = il_typeinfo_lookup(locals, expr->operand);
        if (expr_type_info == NULL) {
            expr_type_info = il_typeinfo_lookup(globals, expr->operand);
        }

        expr_type_info = resolve_owner_type_info(globals, expr_type_info);
        if (expr_type_info != NULL && expr_type_info->children != NULL) {
            return expr_type_info;
        }
    }

    return owner_type_info;
}

static il_typeinfo* resolve_member_chain_target_impl(
    il_typeinfo_collection* globals,
    il_typeinfo* owner_type_info,
    expression_def* expr,
    char* owner_class_name,
    size_t owner_class_name_size,
    char* target_name,
    size_t target_name_size,
    int depth) {
    il_typeinfo* current_owner = resolve_owner_type_info(globals, owner_type_info);
    expression_def* cursor = expr;

    if (owner_class_name != NULL && owner_class_name_size > 0) {
        owner_class_name[0] = '\0';
    }
    if (target_name != NULL && target_name_size > 0) {
        target_name[0] = '\0';
    }

    while (current_owner != NULL && cursor != NULL) {
        if (cursor->operand != NULL && cursor->operand[0] != '\0') {
            il_typeinfo* child = il_typeinfo_lookup_child(current_owner, cursor->operand);
            if (child != NULL) {
                if (cursor->operator != NULL &&
                    is_member_access_operator(cursor->operator) &&
                    cursor->right != NULL) {
                    current_owner = resolve_owner_type_info(globals, child);
                    cursor = cursor->right;
                    depth++;
                    continue;
                }

                // Leaf match: only accept when the walker has actually
                // traversed at least one member-access step (depth > 0).
                // At depth 0 the cursor is the root expression — accepting
                // would bind a plain variable name to a same-named field on
                // the hinted owner type (scope-shadowing collision, e.g.
                // parameter `token` vs field `token`).
                if (depth > 0) {
                    if (owner_class_name != NULL && owner_class_name_size > 0) {
                        sprintf_s(owner_class_name, owner_class_name_size, "%s::", current_owner->use_type_name);
                    }
                    if (target_name != NULL && target_name_size > 0) {
                        strcpy_s(target_name, target_name_size,
                            child->owner_name != NULL && child->owner_name[0] != '\0' ? child->owner_name : cursor->operand);
                    }
                    return child;
                }
            }
        }

        if (cursor->left != NULL) {
            il_typeinfo* nested = resolve_member_chain_target_impl(
                globals,
                current_owner,
                cursor->left,
                owner_class_name,
                owner_class_name_size,
                target_name,
                target_name_size,
                depth);
            if (nested != NULL) {
                return nested;
            }
        }

        cursor = cursor->right;
        depth++;
    }

    return NULL;
}

static il_typeinfo* resolve_member_chain_target(
    il_typeinfo_collection* globals,
    il_typeinfo* owner_type_info,
    expression_def* expr,
    char* owner_class_name,
    size_t owner_class_name_size,
    char* target_name,
    size_t target_name_size) {
    return resolve_member_chain_target_impl(
        globals,
        owner_type_info,
        expr,
        owner_class_name,
        owner_class_name_size,
        target_name,
        target_name_size,
        0);
}

static void emit_il_copy_trimmed_text(
    const char* text,
    size_t text_length,
    char buffer[],
    size_t buffer_size) {
    size_t start = 0;
    size_t end = text_length;
    size_t copy_length = 0;

    if (buffer == NULL || buffer_size == 0) {
        return;
    }

    buffer[0] = '\0';
    if (text == NULL) {
        return;
    }

    while (start < text_length && emit_il_is_space(text[start]) != 0) {
        start++;
    }
    while (end > start && emit_il_is_space(text[end - 1]) != 0) {
        end--;
    }

    copy_length = end > start ? (end - start) : 0;
    if (copy_length >= buffer_size) {
        copy_length = buffer_size - 1;
    }

    if (copy_length > 0) {
        size_t i = 0;
        for (i = 0; i < copy_length; i++) {
            buffer[i] = text[start + i];
        }
    }
    buffer[copy_length] = '\0';
}

static void emit_il_copy_trimmed_text_range(
    const char* text,
    size_t text_offset,
    size_t text_length,
    char buffer[],
    size_t buffer_size) {
    size_t start = 0;
    size_t end = text_length;
    size_t copy_length = 0;

    if (buffer == NULL || buffer_size == 0) {
        return;
    }

    buffer[0] = '\0';
    if (text == NULL) {
        return;
    }

    while (start < text_length && emit_il_is_space(text[text_offset + start]) != 0) {
        start++;
    }
    while (end > start && emit_il_is_space(text[text_offset + end - 1]) != 0) {
        end--;
    }

    copy_length = end > start ? (end - start) : 0;
    if (copy_length >= buffer_size) {
        copy_length = buffer_size - 1;
    }

    if (copy_length > 0) {
        size_t i = 0;
        for (i = 0; i < copy_length; i++) {
            buffer[i] = text[text_offset + start + i];
        }
    }
    buffer[copy_length] = '\0';
}

static int emit_il_text_slice_equals(
    const char* text,
    size_t text_offset,
    size_t text_length,
    const char* expected) {
    size_t expected_length = 0;
    size_t i = 0;

    if (text == NULL || expected == NULL) {
        return 0;
    }

    expected_length = strlen(expected);
    if (text_length != expected_length) {
        return 0;
    }

    for (i = 0; i < text_length; i++) {
        if (text[text_offset + i] != expected[i]) {
            return 0;
        }
    }

    return 1;
}

static int emit_il_parse_pal_parameter(
    const char* parameter_text,
    char parameter_type_name[],
    size_t parameter_type_name_length,
    char parameter_name[],
    size_t parameter_name_length) {
    char trimmed_parameter[EMIT_IL_PAL_PARAMETER_TEXT_CAPACITY] = { 0 };
    char type_candidate[EMIT_IL_PAL_PARAMETER_TEXT_CAPACITY] = { 0 };
    int last_space_idx = -1;
    size_t trimmed_len = 0;

    if (parameter_type_name == NULL || parameter_type_name_length == 0) {
        return 0;
    }

    parameter_type_name[0] = '\0';
    if (parameter_name != NULL && parameter_name_length > 0) {
        parameter_name[0] = '\0';
    }

    if (parameter_text == NULL) {
        return 0;
    }

    emit_il_copy_trimmed_text(parameter_text, strlen(parameter_text), trimmed_parameter, EMIT_IL_PAL_PARAMETER_TEXT_CAPACITY);
    if (trimmed_parameter[0] == '\0') {
        return 0;
    }

    trimmed_len = strlen(trimmed_parameter);
    {
        int i = 0;
        for (i = (int)trimmed_len - 1; i >= 0; i--) {
            if (trimmed_parameter[i] == ' ') {
                last_space_idx = i;
                break;
            }
        }
    }

    if (last_space_idx > 0) {
        char ch = trimmed_parameter[last_space_idx + 1];
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_') {
            emit_il_copy_trimmed_text(trimmed_parameter, (size_t)last_space_idx, type_candidate, EMIT_IL_PAL_PARAMETER_TEXT_CAPACITY);
            if (strcmp(type_candidate, "class") != 0 &&
                strcmp(type_candidate, "valuetype") != 0) {
                strcpy_s(parameter_type_name, parameter_type_name_length, type_candidate);
                if (parameter_name != NULL && parameter_name_length > 0) {
                    size_t j = 0;
                    size_t src = (size_t)(last_space_idx + 1);
                    while (trimmed_parameter[src] != '\0' && j < parameter_name_length - 1) {
                        parameter_name[j] = trimmed_parameter[src];
                        j++;
                        src++;
                    }
                    parameter_name[j] = '\0';
                }
                return 1;
            }
        }
    }

    strcpy_s(parameter_type_name, parameter_type_name_length, trimmed_parameter);
    return 1;
}

static il_typeinfo* emit_il_create_pal_function_type(
    const char* function_name,
    const char* return_type_name,
    const char* parameter_list,
    il_typeinfo_collection* globals) {
    il_typeinfo* return_type_info = NULL;
    il_typeinfo* function_type_info = NULL;

    if (function_name == NULL || function_name[0] == '\0' ||
        return_type_name == NULL || return_type_name[0] == '\0' ||
        globals == NULL) {
        return NULL;
    }

    return_type_info = emit_il_map_pal_return_type(globals, return_type_name);
    function_type_info = il_typeinfo_parse_il_typeinfo(return_type_info, (char*)function_name);
    if (function_type_info == NULL) {
        return NULL;
    }

    function_type_info->children = list_create(4);
    if (function_type_info->children == NULL) {
        il_typeinfo_destroy(function_type_info);
        return NULL;
    }

    if (parameter_list != NULL && parameter_list[0] != '\0') {
        char parameter_buffer[EMIT_IL_PAL_PARAMETER_LIST_CAPACITY] = { 0 };
        char* context = NULL;
        char* parameter_token = NULL;
        int parameter_index = 0;

        strcpy_s(parameter_buffer, EMIT_IL_PAL_PARAMETER_LIST_CAPACITY, parameter_list);
        parameter_token = strtok_s(parameter_buffer, ",", &context);
        while (parameter_token != NULL) {
            char parameter_type_name[EMIT_IL_PAL_TYPE_NAME_CAPACITY] = { 0 };
            char parameter_name[EMIT_IL_PAL_PARAMETER_NAME_CAPACITY] = { 0 };
            char fallback_parameter_name[EMIT_IL_PAL_FALLBACK_NAME_CAPACITY] = { 0 };
            il_typeinfo* parameter_type_info = NULL;
            il_typeinfo* parameter_info = NULL;
            int owns_parameter_type_info = 0;
            int is_managed_varargs_parameter = 0;

            if (emit_il_parse_pal_parameter(
                    parameter_token,
                    parameter_type_name,
                    EMIT_IL_PAL_TYPE_NAME_CAPACITY,
                    parameter_name,
                    EMIT_IL_PAL_PARAMETER_NAME_CAPACITY) == 1) {
                is_managed_varargs_parameter = strcmp(parameter_type_name, "object[]") == 0;
                if (strchr(parameter_type_name, '[') != NULL || strchr(parameter_type_name, ']') != NULL) {
                    parameter_type_info = il_typeinfo_parse_il_typeinfo(NULL, parameter_type_name);
                    owns_parameter_type_info = parameter_type_info != NULL ? 1 : 0;
                }
                else {
                    parameter_type_info = emit_il_map_pal_return_type(globals, parameter_type_name);
                }
                if (parameter_type_info == NULL) {
                    parameter_type_info = emit_il_get_or_register_type(globals, parameter_type_name, parameter_type_name);
                }

                if (parameter_name[0] == '\0') {
                    sprintf_s(fallback_parameter_name, EMIT_IL_PAL_FALLBACK_NAME_CAPACITY, "arg%d", parameter_index);
                }
                parameter_info = il_typeinfo_parse_il_typeinfo(
                    parameter_type_info,
                    parameter_name[0] != '\0' ? parameter_name : fallback_parameter_name);
                if (parameter_info == NULL) {
                    if (owns_parameter_type_info != 0) {
                        il_typeinfo_destroy(parameter_type_info);
                    }
                    il_typeinfo_destroy(function_type_info);
                    return NULL;
                }

                if (is_managed_varargs_parameter != 0) {
                    strcpy_s(parameter_info->owner_name, sizeof(parameter_info->owner_name), EMIT_IL_VARARGS_PARAM_NAME);
                }
                parameter_info->kind = il_typeinfo_kind_arg;
                if (list_add(function_type_info->children, parameter_info) != 0) {
                    il_typeinfo_destroy(parameter_info);
                    if (owns_parameter_type_info != 0) {
                        il_typeinfo_destroy(parameter_type_info);
                    }
                    il_typeinfo_destroy(function_type_info);
                    return NULL;
                }
                if (owns_parameter_type_info != 0) {
                    il_typeinfo_destroy(parameter_type_info);
                }
                parameter_index++;
            }

            parameter_token = strtok_s(NULL, ",", &context);
        }
    }

    return function_type_info;
}

static il_typeinfo* emit_il_lookup_pal_function_type(
    const char* function_name,
    il_typeinfo_collection* globals) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    const char* method_prefix = ".method public hidebysig static ";
    size_t method_prefix_length = strlen(".method public hidebysig static ");

    if (function_name == NULL || function_name[0] == '\0' || globals == NULL) {
        return NULL;
    }

    if (pal_path == NULL) {
        return NULL;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return NULL;
    }

    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        const char* signature = strstr(line, method_prefix);
        size_t sig_len = 0;
        size_t param_idx = 0;
        size_t param_end_idx = 0;
        size_t method_start_idx = 0;
        size_t return_end_idx = 0;
        char return_type_name[EMIT_IL_PAL_TYPE_NAME_CAPACITY] = { 0 };
        char parameter_list[EMIT_IL_PAL_PARAMETER_LIST_CAPACITY] = { 0 };
        char name_pattern[EMIT_IL_PAL_NAME_PATTERN_CAPACITY] = { 0 };
        il_typeinfo* function_type_info = NULL;
        size_t function_name_length = 0;
        int found_paren = 0;
        int found_close = 0;

        if (signature == NULL) {
            continue;
        }

        sig_len = strlen(signature);
        sprintf_s(name_pattern, EMIT_IL_PAL_NAME_PATTERN_CAPACITY, " %s(", function_name);
        if (strstr(line, name_pattern) == NULL) {
            continue;
        }

        {
            size_t si = 0;
            for (si = method_prefix_length; si < sig_len; si++) {
                if (signature[si] == '(') {
                    param_idx = si;
                    found_paren = 1;
                    break;
                }
            }
        }
        if (!found_paren) {
            continue;
        }

        {
            size_t si = 0;
            for (si = param_idx + 1; si < sig_len; si++) {
                if (signature[si] == ')') {
                    param_end_idx = si;
                    found_close = 1;
                    break;
                }
            }
        }
        if (!found_close) {
            continue;
        }

        method_start_idx = param_idx;
        while (method_start_idx > 0 && emit_il_is_space(signature[method_start_idx - 1]) == 0) {
            method_start_idx--;
        }

        function_name_length = strlen(function_name);
        if (param_idx - method_start_idx != function_name_length ||
            strstr(line, name_pattern) == NULL) {
            continue;
        }

        return_end_idx = method_start_idx;
        while (return_end_idx > method_prefix_length && emit_il_is_space(signature[return_end_idx - 1]) != 0) {
            return_end_idx--;
        }

        if (return_end_idx <= method_prefix_length ||
            return_end_idx - method_prefix_length >= EMIT_IL_PAL_TYPE_NAME_CAPACITY) {
            continue;
        }

        emit_il_copy_trimmed_text_range(
            signature,
            method_prefix_length,
            return_end_idx - method_prefix_length,
            return_type_name,
            EMIT_IL_PAL_TYPE_NAME_CAPACITY);
        if (param_end_idx > param_idx + 1) {
            emit_il_copy_trimmed_text_range(
                signature,
                param_idx + 1,
                param_end_idx - param_idx - 1,
                parameter_list,
                EMIT_IL_PAL_PARAMETER_LIST_CAPACITY);
        }

        function_type_info = emit_il_create_pal_function_type(function_name, return_type_name, parameter_list, globals);
        if (function_type_info == NULL) {
            fclose(pal_file);
            return NULL;
        }

        fclose(pal_file);
        return function_type_info;
    }

    fclose(pal_file);
    return NULL;
}

// Look up a PAL static field by name. Scans the PAL IL file for
// ".field public static <type> <name>" lines inside the PALIL class.
// Returns a registered type_info for the field, or NULL if not found.
static il_typeinfo* emit_il_lookup_pal_static_field(
    const char* field_name,
    il_typeinfo_collection* globals) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    int inside_palil = 0;

    if (field_name == NULL || field_name[0] == '\0' || globals == NULL || pal_path == NULL) {
        return NULL;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return NULL;
    }

    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        // track when we enter/leave the PALIL class
        if (strstr(line, ".class") != NULL && strstr(line, "PALIL") != NULL) {
            inside_palil = 1;
            continue;
        }
        if (inside_palil && line[0] == '}') {
            inside_palil = 0;
            continue;
        }
        if (!inside_palil) continue;

        const char* field_decl = strstr(line, ".field public static ");
        size_t decl_len = 0;
        size_t name_end_idx = 0;
        size_t name_start_idx = 0;
        size_t name_len = 0;
        if (field_decl == NULL) continue;

        // parse: ".field public static <type> <name>"
        // e.g.  ".field public static class FILE stdout"
        field_decl += strlen(".field public static ");
        decl_len = strlen(field_decl);

        // find the field name (last whitespace-delimited token on the line)
        name_end_idx = decl_len;
        while (name_end_idx > 0 && (field_decl[name_end_idx - 1] == '\n' || field_decl[name_end_idx - 1] == '\r' || field_decl[name_end_idx - 1] == ' ')) {
            name_end_idx--;
        }
        name_start_idx = name_end_idx;
        while (name_start_idx > 0 && field_decl[name_start_idx - 1] != ' ') {
            name_start_idx--;
        }

        if (name_start_idx >= name_end_idx) continue;

        name_len = name_end_idx - name_start_idx;
        if (name_len != strlen(field_name) || strncmp(field_decl + name_start_idx, field_name, name_len) != 0) {
            continue;
        }

        // extract the type portion (everything between "static " and the field name)
        {
            char field_type_name[128] = { 0 };
            size_t type_end_idx = name_start_idx;
            size_t type_len = 0;
            il_typeinfo* base_type = NULL;
            il_typeinfo* field_info = NULL;

            while (type_end_idx > 0 && field_decl[type_end_idx - 1] == ' ') type_end_idx--;
            if (type_end_idx == 0) continue;
            type_len = type_end_idx;
            if (type_len >= sizeof(field_type_name)) continue;
            strncpy_s(field_type_name, sizeof(field_type_name), field_decl, type_len);
            field_type_name[type_len] = '\0';

            fclose(pal_file);

            // register or find the underlying type (e.g. "class FILE" -> register as class)
            base_type = emit_il_map_pal_return_type(globals, field_type_name);
            if (base_type == NULL) {
                base_type = emit_il_get_or_register_type(globals, field_type_name, field_type_name);
            }

            // create a type_info for this specific field
            field_info = il_typeinfo_parse_il_typeinfo(base_type, (char*)field_name);
            if (field_info == NULL) return NULL;

            field_info->kind = il_typeinfo_kind_global;
            field_info->attributes |= il_typeinfo_attributes_static;
            if (strncmp(field_type_name, "class ", 6) == 0) {
                field_info->attributes |= il_typeinfo_attributes_class;
            }
            // store the declaring class so emit_il_load uses "PALIL::" prefix
            strcpy_s(field_info->def_type_name, sizeof(field_info->def_type_name), "PALIL");

            il_typeinfo_collection_add(globals, field_info);
            return field_info;
        }
    }

    fclose(pal_file);
    return NULL;
}

static il_typeinfo* emit_il_register_pal_static_field(
    il_typeinfo_collection* globals,
    const char* field_name,
    const char* field_type_name) {
    il_typeinfo* base_type = NULL;
    il_typeinfo* field_info = NULL;

    if (globals == NULL || field_name == NULL || field_type_name == NULL) {
        return NULL;
    }

    base_type = emit_il_map_pal_return_type(globals, field_type_name);
    if (base_type == NULL) {
        base_type = emit_il_get_or_register_type(globals, field_type_name, field_type_name);
    }
    if (base_type == NULL) {
        return NULL;
    }

    field_info = il_typeinfo_parse_il_typeinfo(base_type, (char*)field_name);
    if (field_info == NULL) {
        return NULL;
    }

    field_info->kind = il_typeinfo_kind_global;
    field_info->attributes |= il_typeinfo_attributes_static | il_typeinfo_attributes_class;
    strcpy_s(field_info->def_type_name, sizeof(field_info->def_type_name), "PALIL");
    il_typeinfo_collection_add(globals, field_info);
    return field_info;
}

static int is_static_global_class(const char* class_name) {
    return class_name != NULL &&
           class_name[0] != '\0' &&
           (strcmp(class_name, "Global::") == 0 || strcmp(class_name, "PALIL::") == 0);
}

// search all enum types in globals for a matching literal field name
// returns the ordinal value of the enum member, or -1 if not found
static int emit_il_lookup_enum_ordinal(
    const char* name,
    il_typeinfo_collection* globals) {
    if (name == NULL || globals == NULL) return -1;

    // Look up the computed enum value from the registration table
    for (int i = 0; i < enum_value_count; i++) {
        if (strcmp(enum_value_names[i], name) == 0) {
            return enum_value_values[i];
        }
    }
    return -1;
}

static int type_is_store_compatible(il_typeinfo* destination_type, il_typeinfo* value_type) {
    if (destination_type == NULL || value_type == NULL) {
        return 0;
    }

    if (is_managed_reference_type(destination_type) != is_managed_reference_type(value_type)) {
        return 0;
    }

    if (is_managed_reference_type(destination_type)) {
        if (strcmp(destination_type->use_type_name, value_type->use_type_name) != 0 &&
            strcmp(destination_type->use_type_name, "object") != 0 &&
            strcmp(destination_type->use_type_name, "[mscorlib]System.Object") != 0 &&
            strcmp(value_type->use_type_name, "object") != 0 &&
            strcmp(value_type->use_type_name, "[mscorlib]System.Object") != 0) {
            return 0;
        }
    }

    return 1;
}

static int emit_il_coerce_object_to_managed(il_typeinfo* destination_type, il_typeinfo* value_type) {
    if (destination_type == NULL || value_type == NULL) {
        return 0;
    }

    if ((strcmp(value_type->use_type_name, "object") == 0 ||
         strcmp(value_type->use_type_name, "[mscorlib]System.Object") == 0) &&
        is_managed_reference_type(destination_type) &&
        strcmp(destination_type->use_type_name, "object") != 0 &&
        strcmp(destination_type->use_type_name, "[mscorlib]System.Object") != 0) {
        emit_op_castclass(&g_emit_ctx, destination_type->use_type_name);
        return 1;
    }

    return 0;
}

static int emit_il_assignment_temp_store(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    emit_op_dup(&g_emit_ctx);
    if ((type_info->attributes & (il_typeinfo_attributes_class |
                                  il_typeinfo_attributes_delegate |
                                  il_typeinfo_attributes_string |
                                  il_typeinfo_attributes_array)) == 0) {
        emit_op_box(&g_emit_ctx, type_info->use_type_name);
    }
    emit_op_stloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
    return 1;
}

static int emit_il_assignment_temp_restore(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    emit_op_ldloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
    if ((type_info->attributes & (il_typeinfo_attributes_class |
                                  il_typeinfo_attributes_delegate |
                                  il_typeinfo_attributes_string |
                                  il_typeinfo_attributes_array)) == 0) {
        emit_op_unbox_any(&g_emit_ctx, type_info->use_type_name);
    }
    else if (strcmp(type_info->use_type_name, "object") != 0) {
        // assign-temp local is 'object'; cast to the concrete reference type
        emit_op_castclass(&g_emit_ctx, type_info->use_type_name);
    }
    return 1;
}

// todo
//   expressions are written in the wrong order
//   scope changes (variable overlap)
//   break/continue have incorrect semantics

typedef enum emit_il_variable_kind_enum {
    emit_il_variable_kind_none = 0,
    emit_il_variable_kind_load_only = 1,
    emit_il_variable_kind_global = 2,
    emit_il_variable_kind_load_and_store = 4,
} emit_il_variable_kind;

typedef enum expression_extensions_enum {
    expression_extension_none = 0,
    expression_extension_simple_assignment = 1,
    expression_extension_array_size = 2,
    expression_extension_assignment = 4,
    expression_extension_member_access = 8,
    expression_extension_byref_address = 16
} expression_extensions;

int emit_il_variable(variable_def* variable, 
    emit_il_variable_kind kind,
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals);

int emit_il_setup_for_method_call(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals,
        char* param_types,
        int length,
        int readonly);

il_typeinfo* emit_il_expression(
        expression_def* expression, 
        il_typeinfo* type_info, 
        il_typeinfo_collection* locals, 
        il_typeinfo_collection* globals,
        expression_extensions extra);

int emit_il_native_int_size_mul(
        expression_def* expression, 
        il_typeinfo* operand_type_info, 
        il_typeinfo* type_info);

il_typeinfo* lookup_type_info_by_expression(
                    expression_def* expr, 
                    il_typeinfo_collection* local, 
                    il_typeinfo_collection* globals);

static int emit_il_extract_designated_member_name(const char* designator, char* out_name, size_t out_size);
static int emit_il_class_initializer(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals);
static il_typeinfo* emit_il_compound_literal(
        expression_def* expression,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals);

static void destroy_emit_il_temp_functions(list* functions, list* temp_functions) {
    if (temp_functions != NULL) {
        for (int i = 0; i < temp_functions->length; i++) {
            function_def_destroy((function_def*)list_get(temp_functions, i));
        }
        list_destroy(temp_functions);
    }

    if (functions != NULL) {
        list_destroy(functions);
    }
}

static void sanitize_emit_il_message(const char* input, char output[], size_t output_size) {
    size_t out_index = 0;

    if (output == NULL || output_size == 0) {
        return;
    }

    output[0] = '\0';
    if (input == NULL) {
        return;
    }

    for (size_t i = 0; input[i] != '\0' && out_index + 1 < output_size; i++) {
        char ch = input[i];
        if (ch == '\r' || ch == '\n') {
            if (out_index > 0 && output[out_index - 1] != ' ') {
                output[out_index++] = ' ';
            }
            continue;
        }
        if (ch == '"' || ch == '\\') {
            output[out_index++] = '\'';
            continue;
        }
        output[out_index++] = ch;
    }

    output[out_index] = '\0';
}

static void escape_emit_il_string_literal(const char* input, char output[], size_t output_size) {
    size_t out_index = 0;
    size_t input_start = 0;
    size_t input_end = 0;

    if (output == NULL || output_size == 0) {
        return;
    }

    output[0] = '\0';
    if (input == NULL) {
        return;
    }

    while (((input[input_end]) & 0xff) != 0) {
        input_end++;
    }
    if (input_end >= 4 &&
        input[0] == '\\' && input[1] == '"' &&
        input[input_end - 2] == '\\' && input[input_end - 1] == '"') {
        input_start = 2;
        input_end -= 2;
    }
    else if (input_end >= 4 && input[0] == '\\' && input[1] == '"') {
        for (size_t scan = input_end; scan >= 4; scan--) {
            if (input[scan - 2] == '\\' && input[scan - 1] == '"') {
                input_start = 2;
                input_end = scan - 2;
                break;
            }
        }
    }
    else if (input_end >= 2 && input[0] == '"' && input[input_end - 1] == '"') {
        input_start = 1;
        input_end--;
    }
    else if (input_end >= 2 && input[0] == '"') {
        for (size_t scan = input_end; scan >= 2; scan--) {
            if (input[scan - 1] == '"') {
                input_start = 1;
                input_end = scan - 1;
                break;
            }
        }
    }

    for (size_t i = input_start; i < input_end && out_index + 1 < output_size; i++) {
        char ch = input[i];

        if (out_index == 0 && ch == '"') {
            continue;
        }
        if (out_index == 0 && ch == '\\' && i + 1 < input_end && input[i + 1] == '"') {
            i++;
            continue;
        }

        if (ch == '\\' && i + 1 < input_end && input[i + 1] == '"') {
            if (out_index + 2 >= output_size) {
                break;
            }
            output[out_index++] = '\\';
            output[out_index++] = '"';
            i++;
            continue;
        }

        if (ch == '\\' && i + 1 < input_end) {
            char escaped = input[i + 1];
            if (escaped == 'n' || escaped == 'r' || escaped == 't' || escaped == '\\') {
                if (out_index + 2 >= output_size) {
                    break;
                }
                output[out_index++] = '\\';
                output[out_index++] = (char)escaped;
                i++;
                continue;
            }
            if (escaped == '\'' || escaped == '?') {
                output[out_index++] = (char)escaped;
                i++;
                continue;
            }
            if (escaped == '0' || escaped == 'a' || escaped == 'b' || escaped == 'f' || escaped == 'v') {
                const char* unicode_escape = "\\u0000";
                size_t escape_index = 0;
                if (escaped == 'a') unicode_escape = "\\u0007";
                else if (escaped == 'b') unicode_escape = "\\u0008";
                else if (escaped == 'f') unicode_escape = "\\u000C";
                else if (escaped == 'v') unicode_escape = "\\u000B";
                while (unicode_escape[escape_index] != '\0') {
                    if (out_index + 1 >= output_size) {
                        break;
                    }
                    output[out_index] = unicode_escape[escape_index];
                    out_index++;
                    escape_index++;
                }
                if (unicode_escape[escape_index] != '\0') {
                    break;
                }
                i++;
                continue;
            }
        }

        if (ch == '\r' || ch == '\n') {
            if (out_index > 0 && output[out_index - 1] != ' ') {
                output[out_index++] = ' ';
            }
            continue;
        }

        if (ch == '"' || ch == '\\') {
            if (out_index + 2 >= output_size) {
                break;
            }
            output[out_index++] = '\\';
            output[out_index++] = (char)ch;
            continue;
        }

        if (ch == '\t') {
            if (out_index + 2 >= output_size) {
                break;
            }
            output[out_index++] = '\\';
            output[out_index++] = 't';
            continue;
        }

        if (ch < 0x20) {
            int high_nibble = 0;
            int low_nibble = 0;
            if (out_index + 6 >= output_size) {
                break;
            }
            high_nibble = (ch >> 4) & 0xF;
            low_nibble = ch & 0xF;
            output[out_index++] = '\\';
            output[out_index++] = 'u';
            output[out_index++] = '0';
            output[out_index++] = '0';
            output[out_index++] = high_nibble < 10 ? (char)('0' + high_nibble) : (char)('A' + high_nibble - 10);
            output[out_index++] = low_nibble < 10 ? (char)('0' + low_nibble) : (char)('A' + low_nibble - 10);
            continue;
        }

        output[out_index++] = (char)ch;
    }

    output[out_index] = '\0';
}

static void find_last_emit_il_issue(FILE* source, char* buffer, size_t buffer_size) {
    char line[EMIT_IL_DIAGNOSTIC_LINE_CAPACITY];

    if (buffer == NULL || buffer_size == 0) {
        return;
    }

    buffer[0] = '\0';
    if (source == NULL) {
        return;
    }

    rewind(source);
    while (fgets(line, (size_t)EMIT_IL_DIAGNOSTIC_LINE_CAPACITY, source) != NULL) {
        if (strstr(line, "err:") != NULL || strstr(line, "not supported") != NULL) {
            if (strstr(line, "err: failed to emit basic blocks for function") != NULL) {
                continue;
            }
            if (strstr(line, "err: failed to emit expression block") != NULL ||
                strstr(line, "err: failed to emit variable block") != NULL ||
                strstr(line, "err: failed to emit return block") != NULL) {
                continue;
            }
            if (strstr(line, "err: failed to emit ") != NULL) {
                continue;
            }
            sanitize_emit_il_message(line, buffer, buffer_size);
        }
    }
    rewind(source);
}

static int copy_emit_il_output(FILE* source, FILE* destination) {
    char buffer[1024];
    size_t bytes_read = 0;

    if (source == NULL || destination == NULL) {
        return 0;
    }

    rewind(source);
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), source)) > 0) {
        if (fwrite(buffer, 1, bytes_read, destination) != bytes_read) {
            rewind(source);
            return 0;
        }
    }

    rewind(source);
    return 1;
}

static int emit_il_extract_designated_member_name(const char* designator, char* out_name, size_t out_size) {
    const char* start = NULL;
    size_t length = 0;

    if (designator == NULL || out_name == NULL || out_size == 0) {
        return 0;
    }

    out_name[0] = '\0';
    start = strrchr(designator, '.');
    if (start == NULL) {
        start = designator;
    }
    else {
        start++;
    }

    while (*start == ' ' || *start == '\t') {
        start++;
    }

    while (start[length] != '\0' &&
           start[length] != '[' &&
           start[length] != ' ' &&
           start[length] != '\t') {
        length++;
    }

    if (length == 0 || length + 1 > out_size) {
        return 0;
    }

    strncpy_s(out_name, out_size, start, length);
    return 1;
}

static int emit_il_class_initializer(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals) {
    il_typeinfo* resolved_type_info = type_info;
    char class_name[128] = {0};

    if (expression == NULL || type_info == NULL) {
        return 0;
    }

    if ((resolved_type_info->attributes & il_typeinfo_attributes_class) == 0) {
        fprintf(stderr, "err: invalid non-class initializer target %s\n", resolved_type_info->use_type_name);
        return 0;
    }

    if (resolved_type_info->children == NULL) {
        il_typeinfo* lookup_type_info = il_typeinfo_lookup(globals, resolved_type_info->use_type_name);
        if (lookup_type_info != NULL) {
            resolved_type_info = lookup_type_info;
        }
    }

    emit_il_comment("construct initialized value of type %s", resolved_type_info->use_type_name);
    {
        char ctor_sig[256];
        snprintf(ctor_sig, sizeof(ctor_sig), "instance void %s::.ctor()", resolved_type_info->use_type_name);
        emit_op_newobj(&g_emit_ctx, ctor_sig);
    }

    if (expression->array_details == NULL) {
        return 1;
    }

    sprintf_s(class_name, sizeof(class_name), "%s::", resolved_type_info->use_type_name);
    for (int i = 0; i < expression->array_details->length; i++) {
        expression_def* initializer = list_get(expression->array_details, i);
        expression_def* value_expression = initializer;
        il_typeinfo* field_type_info = NULL;
        char designated_name[128] = {0};

        if (initializer == NULL) {
            continue;
        }

        if (initializer->kind == expression_kind_operator &&
            initializer->operator != NULL &&
            strcmp(initializer->operator, "=") == 0) {
            value_expression = initializer->right;

            if (initializer->operand != NULL &&
                emit_il_extract_designated_member_name(initializer->operand, designated_name, sizeof(designated_name)) == 1) {
                field_type_info = il_typeinfo_lookup_child(resolved_type_info, designated_name);
            }
            else if (initializer->left != NULL &&
                     initializer->left->operand != NULL &&
                     emit_il_extract_designated_member_name(initializer->left->operand, designated_name, sizeof(designated_name)) == 1) {
                field_type_info = il_typeinfo_lookup_child(resolved_type_info, designated_name);
            }
        }

        if (field_type_info == NULL &&
            resolved_type_info->children != NULL &&
            i < resolved_type_info->children->length) {
            field_type_info = list_get(resolved_type_info->children, i);
        }

        if (field_type_info == NULL || value_expression == NULL) {
            fprintf(stderr, "err: failed to map class initializer %d for %s\n", i, resolved_type_info->use_type_name);
            return 0;
        }

        // For array-typed fields with a zero initializer, skip the explicit null
        // assignment.  The constructor already allocated the managed array; writing
        // null here would destroy that allocation.
        if (value_expression->kind == expression_kind_constant_number &&
            value_expression->operand != NULL &&
            strcmp(value_expression->operand, "0") == 0 &&
            (field_type_info->attributes & il_typeinfo_attributes_array) != 0) {
            continue;
        }

        emit_il_comment("initialize field %s for %s", field_type_info->owner_name, resolved_type_info->use_type_name);
        emit_op_dup(&g_emit_ctx);

        if (value_expression->kind == expression_kind_array_initialization &&
            (field_type_info->attributes & il_typeinfo_attributes_class) != 0) {
            if (emit_il_class_initializer(value_expression, field_type_info, locals, globals) != 1) {
                fprintf(stderr, "err: failed to emit nested class initializer %s\n", field_type_info->owner_name);
                return 0;
            }
        }
        else if (value_expression->kind == expression_kind_constant_number &&
                 value_expression->operand != NULL &&
                 strcmp(value_expression->operand, "0") == 0 &&
                 (field_type_info->attributes & (il_typeinfo_attributes_class |
                                                 il_typeinfo_attributes_string |
                                                 il_typeinfo_attributes_delegate |
                                                 il_typeinfo_attributes_array)) != 0) {
            emit_op_ldnull(&g_emit_ctx);
        }
        else if (emit_il_expression(value_expression, field_type_info, locals, globals, expression_extension_none) == NULL) {
            fprintf(stderr, "err: failed to emit class field initializer %s\n", field_type_info->owner_name);
            return 0;
        }

        if (emit_il_store(field_type_info->owner_name, 0 /* emit_il_load_store_modifier_none */, field_type_info, class_name) != 1) {
            fprintf(stderr, "err: failed to store class field initializer %s\n", field_type_info->owner_name);
            return 0;
        }
    }

    return 1;
}

static il_typeinfo* emit_il_compound_literal(
        expression_def* expression,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals) {
    il_typeinfo* cast_type_info = NULL;

    if (expression == NULL ||
        expression->kind != expression_kind_cast ||
        expression->operand == NULL ||
        expression->right == NULL ||
        expression->right->kind != expression_kind_array_initialization) {
        return NULL;
    }

    cast_type_info = il_typeinfo_lookup(globals, expression->operand);
    if (cast_type_info == NULL) {
        cast_type_info = il_typeinfo_parse_il_typeinfo(NULL, expression->operand);
        if (cast_type_info == NULL) {
            fprintf(stderr, "err: failed to generate type info for compound literal %s\n", expression->operand);
            return NULL;
        }
        il_typeinfo_collection_add(globals, cast_type_info);
    }

    if ((cast_type_info->attributes & il_typeinfo_attributes_class) != 0) {
        if (emit_il_class_initializer(expression->right, cast_type_info, locals, globals) != 1) {
            return NULL;
        }
        return cast_type_info;
    }

    if ((cast_type_info->attributes & (il_typeinfo_attributes_8bits |
                                       il_typeinfo_attributes_16bits |
                                       il_typeinfo_attributes_32bits |
                                       il_typeinfo_attributes_64bits |
                                       il_typeinfo_attributes_real |
                                       il_typeinfo_attributes_char |
                                       il_typeinfo_attributes_native_int |
                                       il_typeinfo_attributes_string)) != 0) {
        expression_def* value_expression = NULL;

        if (expression->right->array_details == NULL || expression->right->array_details->length == 0) {
            fprintf(stderr, "err: scalar compound literal is missing an initializer for %s\n", expression->operand);
            return NULL;
        }

        value_expression = list_get(expression->right->array_details, 0);
        if (value_expression == NULL) {
            fprintf(stderr, "err: failed to emit scalar compound literal for %s\n", expression->operand);
            return NULL;
        }
        if (emit_il_expression(value_expression, cast_type_info, locals, globals, expression_extension_none) == NULL) {
            fprintf(stderr, "err: failed to emit scalar compound literal for %s\n", expression->operand);
            return NULL;
        }
        return cast_type_info;
    }

    fprintf(stderr, "err: compound literal for type %s is not yet supported in IL\n", expression->operand);
    return NULL;
}

static int emit_il_unsupported_method(
    function_def* function,
    il_typeinfo* type_info,
    const char* params,
    const char* reason) {
    char reason_comment[512];
    char reason_literal[512];

    if (function == NULL || type_info == NULL) {
        return 0;
    }

    sanitize_emit_il_message(reason, reason_comment, sizeof(reason_comment));
    sanitize_emit_il_message(reason, reason_literal, sizeof(reason_literal));

    if (emit_il_method_header(type_info->use_type_name, function->name, (char*)(params != NULL ? params : "")) != 1) {
        return 0;
    }

    fprintf(emit_output, "    .locals init ()\n");
    if (reason_comment[0] != '\0') {
        fprintf(emit_output, "    // unsupported IL fallback: %s\n", reason_comment);
    }
    else {
        fprintf(emit_output, "    // unsupported IL fallback for %s\n", function->name);
    }

    if (reason_literal[0] == '\0') {
        snprintf(reason_literal, sizeof(reason_literal), "IL emission is not yet supported for %s", function->name);
    }

    emit_op_ldstr(&g_emit_ctx, reason_literal);
    emit_op_newobj(&g_emit_ctx, "instance void [mscorlib]System.NotSupportedException::.ctor(string)");
    emit_op_throw(&g_emit_ctx);
    emit_il_method_footer(function->name, 0);
    return 1;
}

static int build_emit_il_method_params(
    function_def* function,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals,
    char* params,
    size_t params_size) {
    int random_name_counter = 0;
    variable_collection* cur = NULL;

    if (function == NULL || locals == NULL || globals == NULL || params == NULL || params_size == 0) {
        return 0;
    }

    params[0] = '\0';
    cur = function->parameters;

    // Pre-scan: detect if this function is variadic (has ... parameter).
    // Variadic functions should keep string params — they never modify them.
    int is_variadic_function = 0;
    {
        variable_collection* scan = cur;
        while (scan != NULL) {
            if (scan->variable != NULL && scan->variable->kind == variable_kind_varargs) {
                is_variadic_function = 1;
                break;
            }
            scan = scan->next;
        }
    }

    while (cur != NULL) {
        if (cur->variable != NULL && cur->variable->kind == variable_kind_varargs) {
            il_typeinfo* param_type_info = il_typeinfo_parse_il_typeinfo(NULL, "object[]");
            if (param_type_info == NULL) {
                fprintf(stderr, "err: failed to synthesize managed varargs parameter for %s\n", function->name);
                return 0;
            }

            param_type_info->kind = il_typeinfo_kind_arg;
            strcpy_s(param_type_info->owner_name, sizeof(param_type_info->owner_name), EMIT_IL_VARARGS_PARAM_NAME);
            il_typeinfo_collection_add(locals, param_type_info);

            if (strlen(params) > 0) {
                strcat_s(params, params_size, ", ");
            }
            strcat_s(params, params_size, "object[] ");
            strcat_s(params, params_size, EMIT_IL_VARARGS_PARAM_NAME);
            cur = cur->next;
            continue;
        }

        if (cur->variable == NULL ||
            cur->variable->type_name == NULL ||
            cur->variable->type_name[0] == '\0') {
            cur = cur->next;
            continue;
        }

        il_typeinfo* param_type_info = il_typeinfo_parse_variable_def(cur->variable, il_typeinfo_attributes_none, globals);
        if (param_type_info == NULL) {
            fprintf(stderr, "err: failed to find type info for parameter %s\n", cur->variable != NULL ? cur->variable->name : "(null)");
            return 0;
        }

        param_type_info->kind = il_typeinfo_kind_arg;

        // Non-const char* parameters become char[] (mutable array) rather than string (immutable).
        // This ensures callers passing a char[] local get reference semantics — modifications
        // inside the function are visible to the caller.
        // const char* params stay as string since they are read-only.
        // string[] params (char* argv[]) are excluded — they are arrays of strings.
        // Variadic functions (printf, etc.) are excluded — they never modify their format string.
        // char** params are excluded — they are byref string (pointer-to-pointer).
        // Note: il_typeinfo_attributes_const is stripped during char*→string mapping,
        // so we check the original type_name for "const" instead.
        if ((param_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
            (param_type_info->attributes & il_typeinfo_attributes_byref) == 0 &&
            (param_type_info->attributes & il_typeinfo_attributes_array) == 0 &&
            is_variadic_function == 0 &&
            cur->variable->dereference_count < 2 &&
            (cur->variable->type_name == NULL || strstr(cur->variable->type_name, "const") == NULL)) {
            param_type_info->attributes &= ~il_typeinfo_attributes_string;
            param_type_info->attributes |= il_typeinfo_attributes_char | il_typeinfo_attributes_array;
            strcpy_s(param_type_info->use_type_name, sizeof(param_type_info->use_type_name), "char[]");
            strcpy_s(param_type_info->short_type_name, sizeof(param_type_info->short_type_name), "u2");
        }

        // Detect T** on managed types: in IL this is a byref (managed pointer to ref)
        if (cur->variable->dereference_count == 2 &&
            (param_type_info->attributes & (il_typeinfo_attributes_class | il_typeinfo_attributes_delegate | il_typeinfo_attributes_string)) != 0) {
            param_type_info->attributes |= il_typeinfo_attributes_byref;
        }

        il_typeinfo_collection_add(locals, param_type_info);

        if (strlen(params) > 0) {
            strcat_s(params, params_size, ", ");
        }
        strcat_s(params, params_size, param_type_info->use_type_name);
        if (param_type_info->attributes & il_typeinfo_attributes_byref) {
            strcat_s(params, params_size, "&");
        }
        strcat_s(params, params_size, " ");
        if (cur->variable->name != NULL && strlen(cur->variable->name) > 0) {
            if (param_type_info->is_il_keyword) strcat_s(params, params_size, "'");
            strcat_s(params, params_size, cur->variable->name);
            if (param_type_info->is_il_keyword) strcat_s(params, params_size, "'");
        }
        else {
            char random_name[64];
            snprintf(random_name, sizeof(random_name), "arg%d", random_name_counter++);
            strcat_s(params, params_size, random_name);
        }

        cur = cur->next;
    }

    return 1;
}

static int emit_il_method_core(
    function_def* function,
    il_typeinfo* type_info,
    il_typeinfo_collection* globals,
    il_typeinfo_collection* locals,
    char* params) {
    int count = 0;
    int max_array_dimension = 0;

    if (function == NULL || type_info == NULL || globals == NULL || locals == NULL || params == NULL) {
        return 0;
    }

    if (emit_il_method_header(type_info->use_type_name, function->name, params) != 1) {
        fprintf(stderr, "err: failed to emit method header for %s\n", function->name);
        return 0;
    }

    emit_il_stack_init(&shadow_stack, function->name);

    fprintf(emit_output, "    .locals init (");
    emit_il_locals_count = 0;
    emit_il_locals_max_array_dimension = 0;
    emit_il_string_dest_temp_counter = 0;
    if (emit_il_method_locals(function->basic_blocks, locals, globals) != 1) {
        fprintf(stderr, "err: failed to gather locals for function %s\n", function->name);
        return 0;
    }
    count = emit_il_locals_count;
    max_array_dimension = emit_il_locals_max_array_dimension;

    if (max_array_dimension > 0) {
        for (int i = 0; i < max_array_dimension; i++) {
            fprintf(emit_output, ",\n                  ");
            fprintf(emit_output, "int32 V_%d", i);
        }
    }

    if (count > 0 || max_array_dimension > 0) {
        fprintf(emit_output, ",\n                  ");
    }
    fprintf(emit_output, "object %s", EMIT_IL_ASSIGNMENT_TEMP_LOCAL);

    fprintf(emit_output, ")\n");

    for (int i = 0; i < function->basic_blocks->length; i++) {
        basic_block* block = (basic_block*)function->basic_blocks->values[i];
        if (block == NULL) continue;
        if (block->kind != basic_block_kind_variable) continue;

        variable_collection* cur = block->variable;
        while (cur != NULL) {
            variable_def* variable = cur->variable;
            if (variable->array_sizes != NULL && variable->array_sizes->length > 0) {
                if (emit_il_variable(variable, emit_il_variable_kind_load_and_store, locals, globals) != 1) {
                    fprintf(stderr, "err: failed to emit variable %s expression\n", variable->name);
                    return 0;
                }
            }

            cur = cur->next;
        }
    }

    if (emit_il_basic_blocks(function->basic_blocks, type_info, locals, globals) != 1) {
        fprintf(stderr, "err: failed to emit basic blocks for function %s\n", function->name);
        return 0;
    }

    if (emit_il_default_return(type_info) != 1) {
        fprintf(stderr, "err: failed to emit default return for function %s\n", function->name);
        return 0;
    }

    emit_il_stack_report(&shadow_stack);
    emit_il_method_footer(function->name, 0);
    return 1;
}

static int emit_il_is_int32_compatible_type(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    if (type_info->use_type_name[0] == '\0') {
        return 0;
    }

    if (strcmp(type_info->use_type_name, "int32") == 0 ||
        strcmp(type_info->use_type_name, "int") == 0 ||
        strcmp(type_info->use_type_name, "uint32") == 0) {
        return 1;
    }

    return (type_info->attributes & il_typeinfo_attributes_32bits) != 0;
}

static int emit_il_is_string_array_type(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    if (strcmp(type_info->use_type_name, "string[]") == 0) {
        return 1;
    }

    return (type_info->attributes & il_typeinfo_attributes_array) != 0 &&
           (type_info->attributes & il_typeinfo_attributes_string) != 0;
}

static int emit_il_emit_entrypoint_bridge(il_typeinfo_collection* globals) {
    il_typeinfo* main_type_info = NULL;
    il_typeinfo* first_param_type_info = NULL;
    il_typeinfo* second_param_type_info = NULL;
    int expects_argc = 0;
    int expects_argv = 0;
    int param_count = 0;
    char normalized_return_type_name[128] = { 0 };
    char param_signature[64] = { 0 };
    const char* return_type_name = NULL;

    if (globals == NULL) {
        return 0;
    }

    if (emit_source_il_get_object_mode() != 0) {
        return 1;
    }

    main_type_info = il_typeinfo_lookup(globals, "main");
    if (main_type_info == NULL ||
        (main_type_info->attributes & il_typeinfo_attributes_has_body) == 0) {
        return 1;
    }

    param_count = main_type_info->children != NULL ? main_type_info->children->length : 0;
    if (param_count >= 1) {
        first_param_type_info = (il_typeinfo*)list_get(main_type_info->children, 0);
    }
    if (param_count >= 2) {
        second_param_type_info = (il_typeinfo*)list_get(main_type_info->children, 1);
    }

    if (param_count == 0) {
        param_signature[0] = '\0';
    }
    else if (param_count == 1) {
        if (emit_il_is_int32_compatible_type(first_param_type_info)) {
            expects_argc = 1;
            strcpy_s(param_signature, sizeof(param_signature), "int32");
        }
        else if (emit_il_is_string_array_type(first_param_type_info)) {
            expects_argv = 1;
            strcpy_s(param_signature, sizeof(param_signature), "string[]");
        }
        else {
            emit_il_comment("no executable .entrypoint emitted because main has an unsupported signature");
            return 1;
        }
    }
    else if (param_count == 2 &&
             emit_il_is_int32_compatible_type(first_param_type_info) &&
             emit_il_is_string_array_type(second_param_type_info)) {
        expects_argc = 1;
        expects_argv = 1;
        strcpy_s(param_signature, sizeof(param_signature), "int32, string[]");
    }
    else {
        emit_il_comment("no executable .entrypoint emitted because main has an unsupported signature");
        return 1;
    }

    return_type_name = emit_il_signature_type_name(
        main_type_info,
        normalized_return_type_name,
        sizeof(normalized_return_type_name));

    emit_il_method_header("int32", "Main", "string[] args");
    fprintf(emit_output, "    .entrypoint\n");
    fprintf(emit_output, "    .locals init (string[] argv)\n");
    emit_il_comment("use the full CLR command line so the C-style argv includes argv[0]");
    emit_op_call(&g_emit_ctx, "string[] [mscorlib]System.Environment::GetCommandLineArgs()");
    emit_op_stloc(&g_emit_ctx, "argv");
    emit_il_comment("bridge CLI entrypoint args into the C-style main signature");
    if (expects_argc == 1) {
        emit_op_ldloc(&g_emit_ctx, "argv");
        emit_op_ldlen(&g_emit_ctx);
    }
    if (expects_argv == 1) {
        emit_op_ldloc(&g_emit_ctx, "argv");
    }
    if (strcmp(return_type_name, "void") == 0) {
        char call_sig[256];
        char return_type_buffer[16] = { 0 };
        strcpy_s(return_type_buffer, sizeof(return_type_buffer), "void");
        if (emit_il_build_method_call_signature(
                call_sig,
                sizeof(call_sig),
                return_type_buffer,
                "Global",
                "main",
                param_signature) != 1) {
            fprintf(stderr, "err: failed to build entrypoint bridge call signature\n");
            return 0;
        }
        emit_op_call(&g_emit_ctx, call_sig);
        emit_op_ldc_i4(&g_emit_ctx, 0);
    }
    else {
        char call_sig[256];
        char return_type_buffer[128] = { 0 };
        strcpy_s(return_type_buffer, sizeof(return_type_buffer), return_type_name);
        if (emit_il_build_method_call_signature(
                call_sig,
                sizeof(call_sig),
                return_type_buffer,
                "Global",
                "main",
                param_signature) != 1) {
            fprintf(stderr, "err: failed to build entrypoint bridge call signature\n");
            return 0;
        }
        emit_op_call(&g_emit_ctx, call_sig);
        if (emit_il_is_int32_compatible_type(main_type_info) == 0) {
            emit_il_conversion(il_typeinfo_attributes_32bits);
        }
    }
    emit_op_ret(&g_emit_ctx);
    emit_il_method_footer("Main", 0);
    return 1;
}

// IL snippets
int emit_il_header(int emit_entrypoint) {
    if (emit_source_il_get_object_mode() != 0) {
        fprintf(emit_output, "; CTIO/1\n");
        fprintf(emit_output, "; ctio-module: %s\n", emit_source_il_get_module_name() != NULL ? emit_source_il_get_module_name() : "module");
        fprintf(emit_output, "; ctio-kind: object\n");
        fprintf(emit_output, "; ctio-entrypoint-candidate: %d\n", emit_entrypoint == 1 ? 1 : 0);
        fprintf(emit_output, "\n");
        emit_il_object_section("types");
        return 1;
    }

    fprintf(emit_output, ".assembly extern mscorlib\n");
    fprintf(emit_output, "{\n");
    fprintf(emit_output, "  .publickeytoken = (B7 7A 5C 56 19 34 E0 89 )\n");
    fprintf(emit_output, "  .ver 4:0:0:0\n");
    fprintf(emit_output, "}\n");
    fprintf(emit_output, "\n");
    fprintf(emit_output, ".assembly ctoil_emitted\n");
    fprintf(emit_output, "{\n");
    fprintf(emit_output, "}\n");
    fprintf(emit_output, ".module ctoil_emitted.%s\n", emit_entrypoint == 1 ? "exe" : "dll");
    fprintf(emit_output, "\n");
    return 1;
}

int emit_il_type_header(
    char* type_name) {
    // emit the header for the type
    if (type_name == NULL || strlen(type_name) == 0) {
        fprintf(stderr, "err: type name is NULL or empty\n");
        return 0;
    }
    fprintf(emit_output, ".class public abstract auto ansi sealed beforefieldinit %s extends [mscorlib]System.Object {\n", type_name);
    return 1;
}

int emit_il_type_footer(
    char* type_name) {
    // emit the footer for the type
    if (type_name == NULL || strlen(type_name) == 0) {
        fprintf(stderr, "err: type name is NULL or empty\n");
        return 0;
    }
    fprintf(emit_output, "} //end of class %s\n", type_name);
    fprintf(emit_output, "\n");
    return 1;
}

int emit_il_method_header(
    char* return_type, 
    char* name, 
    char* params) {
    if (strcmp(name, ".ctor") == 0) {
        fprintf(emit_output, "  .method public hidebysig specialname rtspecialname instance %s %s(%s) cil managed {\n", return_type, name, params);
        emit_il_comment("instance constructor body");
    }
    else if (strcmp(name, ".cctor") == 0) {
        fprintf(emit_output, "  .method public hidebysig specialname rtspecialname static %s %s(%s) cil managed {\n", return_type, name, params);
        emit_il_comment("type initializer body");
    }
    else {
        fprintf(emit_output, "  .method public hidebysig static %s %s(%s) cil managed {\n", return_type, name, params);
    }
    fprintf(emit_output, "    .maxstack 64\n");
    return 1;
}

int emit_il_method_footer(
    char* name, 
    int include_ret) {
    if (include_ret == 1) {
        emit_op_ret(&g_emit_ctx);
    }
    fprintf(emit_output, "  } // end of method %s\n", name);
    fprintf(emit_output, "\n");
    return 1;
}

static void emit_il_format_signature_type(const char* raw_type, char* formatted_type, size_t formatted_size) {
    if (formatted_type == NULL || formatted_size == 0) {
        return;
    }

    formatted_type[0] = '\0';
    if (raw_type == NULL || raw_type[0] == '\0') {
        strcpy_s(formatted_type, formatted_size, "void");
        return;
    }

    if (strncmp(raw_type, "class ", 6) == 0 ||
        strncmp(raw_type, "valuetype ", 10) == 0 ||
        raw_type[0] == '[' ||
        strstr(raw_type, "[]") != NULL ||
        strcmp(raw_type, "void") == 0 ||
        strcmp(raw_type, "bool") == 0 ||
        strcmp(raw_type, "char") == 0 ||
        strcmp(raw_type, "string") == 0 ||
        strcmp(raw_type, "object") == 0 ||
        strcmp(raw_type, "native int") == 0 ||
        strncmp(raw_type, "int", 3) == 0 ||
        strncmp(raw_type, "uint", 4) == 0 ||
        strncmp(raw_type, "float", 5) == 0) {
        strcpy_s(formatted_type, formatted_size, raw_type);
        return;
    }

    sprintf_s(formatted_type, formatted_size, "class %s", raw_type);
}

int emit_il_delegate(
    char* return_type, 
    char* name, 
    char* params) {
    char begin_invoke_params[256] = { 0 };
    char signature_return_type[128] = { 0 };

    emit_il_format_signature_type(return_type, signature_return_type, sizeof(signature_return_type));

    if (params != NULL && params[0] != '\0') {
        sprintf_s(begin_invoke_params, sizeof(begin_invoke_params), "%s,\n", params);
    }

    fprintf(emit_output, ".class auto ansi sealed public %s extends [mscorlib]System.MulticastDelegate\n" \
           "{\n" \
           "  .method public hidebysig specialname rtspecialname instance void .ctor(object 'object', native int 'method') runtime managed\n" \
           "  {\n" \
           "  } // end of method %s::.ctor\n", name, name);

    fprintf(emit_output, "  .method public hidebysig newslot virtual instance %s Invoke(%s) runtime managed\n" \
           "  {\n" \
           "  } // end of method %s::Invoke\n", signature_return_type, params != NULL ? params : "", name);

    fprintf(emit_output, "  .method public hidebysig newslot virtual instance class [mscorlib]System.IAsyncResult BeginInvoke(%s" \
           "           class [mscorlib]System.AsyncCallback callback,\n" \
           "           object 'object') runtime managed\n" \
           "  {\n" \
           "  } // end of method %s::BeginInvoke\n", begin_invoke_params, name);

    fprintf(emit_output, "  .method public hidebysig newslot virtual instance %s EndInvoke(class [mscorlib]System.IAsyncResult result) runtime managed\n" \
           "  {\n" \
           "  } // end of method %s::EndInvoke\n", signature_return_type, name);

    fprintf(emit_output, "} // end of class %s\n", name);
    fprintf(emit_output, "\n");

    return 1;
}

int emit_il_operator(
    char* operator) {
    if (strcmp(operator, "==") == 0) {
        // equality check
        emit_op_ceq(&g_emit_ctx);
    }
    else if (strcmp(operator, "!=") == 0) {
        // inequality check
        emit_op_ceq(&g_emit_ctx);
        emit_op_ldc_i4(&g_emit_ctx, 0);
        emit_op_ceq(&g_emit_ctx);
    }
    else if (strcmp(operator, "<") == 0) {
        // less than
        emit_op_clt(&g_emit_ctx);
    }
    else if (strcmp(operator, "<=") == 0) {
        // less than or equal
        emit_op_cgt(&g_emit_ctx);
        emit_op_ldc_i4(&g_emit_ctx, 0);
        emit_op_ceq(&g_emit_ctx);
    }
    else if (strcmp(operator, ">") == 0) {
        // greater than
        emit_op_cgt(&g_emit_ctx);
    }
    else if (strcmp(operator, ">=") == 0) {
        // greater than or equal
        emit_op_clt(&g_emit_ctx);
        emit_op_ldc_i4(&g_emit_ctx, 0);
        emit_op_ceq(&g_emit_ctx);
    }
    else if (strcmp(operator, "+") == 0 || strcmp(operator, "+=") == 0) {
        // addition
        emit_op_add(&g_emit_ctx);
    }
    else if (strcmp(operator, "-") == 0 || strcmp(operator, "-=") == 0) {
        // subtraction
        emit_op_sub(&g_emit_ctx);
    }
    else if (strcmp(operator, "*") == 0 || strcmp(operator, "*=") == 0) {
        // multiplication
        emit_op_mul(&g_emit_ctx);
    }
    else if (strcmp(operator, "/") == 0 || strcmp(operator, "/=") == 0) {
        // division
        emit_op_div(&g_emit_ctx);
    }
    else if (strcmp(operator, "%") == 0 || strcmp(operator, "%=") == 0) {
        // modulo
        emit_op_rem(&g_emit_ctx);
    }
    else if (strcmp(operator, "&&") == 0) {
        // logical and
        emit_op_and(&g_emit_ctx);
    }
    else if (strcmp(operator, "||") == 0) {
        // logical or
        emit_op_or(&g_emit_ctx);
    }
    else if (strcmp(operator, "!") == 0) {
        // logical not
        emit_op_not(&g_emit_ctx);
    }
    else if (strcmp(operator, ">>") == 0 || strcmp(operator, ">>=") == 0) {
        // right shift
        emit_op_shr(&g_emit_ctx);
    }
    else if (strcmp(operator, "<<") == 0 || strcmp(operator, "<<=") == 0) {
        // left shift
        emit_op_shl(&g_emit_ctx);
    }
    else if (strcmp(operator, "&") == 0 || strcmp(operator, "&=") == 0) {
        // bitwise and
        emit_op_and(&g_emit_ctx);
    }
    else if (strcmp(operator, "|") == 0 || strcmp(operator, "|=") == 0) {
        // bitwise or
        emit_op_or(&g_emit_ctx);
    }
    else if (strcmp(operator, "^") == 0 || strcmp(operator, "^=") == 0) {
        // bitwise xor
        emit_op_xor(&g_emit_ctx);
    }
    else if (strcmp(operator, "->") == 0 || strcmp(operator, ".") == 0) {
        // member access - handled else where
    }
    else if (strcmp(operator, ",") == 0) {
        // handled as sequencing in emit_il_expression
    }
    else if (strcmp(operator, "=") == 0) {
        // handled
    }
    else {
        return 0;
    }

    return 1;
}

typedef enum emit_il_load_store_modifier_enum {
    emit_il_load_store_modifier_none = 0,
    emit_il_load_store_modifier_dereference = 1,
    emit_il_load_store_modifier_array = 2,
    emit_il_load_store_modifier_array_element = 4,
    emit_il_load_store_modifier_address = 8,
    emit_il_load_store_modifier_byref_address = 16
} emit_il_load_store_modifier;

char* emit_il_load_suffix(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return "i4";
    }

    if (type_info->short_type_name[0] != '\0') {
        if (strncmp(type_info->short_type_name, "u1", 2) == 0) return "u1";
        if (strncmp(type_info->short_type_name, "u2", 2) == 0) return "u2";
        if (strncmp(type_info->short_type_name, "u4", 2) == 0) return "u4";
        if (strncmp(type_info->short_type_name, "u8", 2) == 0) return "u8";
        if (strncmp(type_info->short_type_name, "i1", 2) == 0) return "i1";
        if (strncmp(type_info->short_type_name, "i2", 2) == 0) return "i2";
        if (strncmp(type_info->short_type_name, "i4", 2) == 0) return "i4";
        if (strncmp(type_info->short_type_name, "i8", 2) == 0) return "i8";
        if (strncmp(type_info->short_type_name, "r4", 2) == 0) return "r4";
        if (strncmp(type_info->short_type_name, "r8", 2) == 0) return "r8";
        if (strncmp(type_info->short_type_name, "ref", 3) == 0) return "ref";
        if (type_info->short_type_name[0] == 'i' && ((type_info->short_type_name[1]) & 0xff) == 0) return "i";
        if (type_info->short_type_name[0] == 'u' && ((type_info->short_type_name[1]) & 0xff) == 0) return "u";
        return type_info->short_type_name;
    }
    if (type_info->attributes & il_typeinfo_attributes_native_int) return "i";
    if (type_info->attributes & il_typeinfo_attributes_class ||
        type_info->attributes & il_typeinfo_attributes_delegate ||
        type_info->attributes & il_typeinfo_attributes_string) return "ref";
    return "i4";
}

char* emit_il_store_suffix(il_typeinfo* type_info) {
    char* load_suffix = emit_il_load_suffix(type_info);

    if (type_info == NULL) {
        return "i4";
    }

    if (strncmp(load_suffix, "u1", 2) == 0) return "i1";
    if (strncmp(load_suffix, "u2", 2) == 0) return "i2";
    if (strncmp(load_suffix, "u4", 2) == 0) return "i4";
    if (strncmp(load_suffix, "u8", 2) == 0) return "i8";
    if (load_suffix[0] == 'u' && ((load_suffix[1]) & 0xff) == 0) return "i";
    return load_suffix;
}

char* emit_il_constant_suffix(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return "i4";
    }

    if (type_info->attributes & il_typeinfo_attributes_real) {
        if (type_info->attributes & il_typeinfo_attributes_32bits) return "r4";
        return "r8";
    }

    if (type_info->attributes & il_typeinfo_attributes_64bits &&
        (type_info->attributes & il_typeinfo_attributes_native_int) == 0) {
        return "i8";
    }

    return "i4";
}

static int emit_il_array_dimension_count(const char* type_name) {
    int count = 0;

    if (type_name == NULL) {
        return 0;
    }

    for (int i = 0; type_name[i] != '\0'; i++) {
        if (type_name[i] == '[' && type_name[i + 1] == ']') {
            count++;
            i++;
        }
    }
    return count;
}

static void emit_il_array_base_type_name(il_typeinfo* type_info, char* output, size_t output_size) {
    char temp[128] = { 0 };

    if (output == NULL || output_size == 0) {
        return;
    }

    output[0] = '\0';
    if (type_info == NULL) {
        strcpy_s(output, output_size, "int32");
        return;
    }

    // copy type name into temp, stripping all [] suffixes
    {
        int src = 0;
        int dst = 0;
        const char* name = type_info->use_type_name;
        while (name[src] != '\0' && dst < (int)sizeof(temp) - 1) {
            if (name[src] == '[' && name[src + 1] == ']') {
                src += 2;
            }
            else {
                temp[dst] = name[src];
                dst++;
                src++;
            }
        }
        temp[dst] = '\0';
    }
    strcpy_s(output, output_size, temp);
}

static il_typeinfo* emit_il_array_index_result_type(
    il_typeinfo* type_info,
    il_typeinfo_collection* globals) {
    char indexed_type_name[128] = {0};
    il_typeinfo* indexed_type_info = NULL;
    int last_bracket_pos = -1;
    int len = 0;

    if (type_info == NULL || (type_info->attributes & il_typeinfo_attributes_array) == 0) {
        return type_info;
    }

    strcpy_s(indexed_type_name, sizeof(indexed_type_name), type_info->use_type_name);
    len = (int)strlen(indexed_type_name);

    // find the position of the last "[]"
    for (int i = 0; i < len - 1; i++) {
        if (indexed_type_name[i] == '[' && indexed_type_name[i + 1] == ']') {
            last_bracket_pos = i;
        }
    }

    if (last_bracket_pos < 0) {
        return type_info;
    }

    // remove the last [] by shifting the tail down
    for (int i = last_bracket_pos; i + 2 <= len; i++) {
        indexed_type_name[i] = indexed_type_name[i + 2];
    }

    // il_typeinfo_lookup uses slice_type_name_only which strips [] from names,
    // so looking up "char[]" would incorrectly return the "char" base type.
    // When the element type is still an array, parse it directly.
    if (strchr(indexed_type_name, '[') != NULL) {
        indexed_type_info = il_typeinfo_parse_il_typeinfo(NULL, indexed_type_name);
        if (indexed_type_info != NULL) {
            il_typeinfo_collection_add(globals, indexed_type_info);
        }
    }
    else {
        indexed_type_info = il_typeinfo_lookup(globals, indexed_type_name);
        if (indexed_type_info == NULL) {
            indexed_type_info = il_typeinfo_parse_il_typeinfo(NULL, indexed_type_name);
            if (indexed_type_info != NULL) {
                il_typeinfo_collection_add(globals, indexed_type_info);
            }
        }
    }

    return indexed_type_info != NULL ? indexed_type_info : type_info;
}

static char* emit_il_array_element_load_suffix(il_typeinfo* type_info) {
    if (type_info != NULL &&
        (type_info->attributes & il_typeinfo_attributes_array) &&
        emit_il_array_dimension_count(type_info->use_type_name) > 1) {
        return "ref";
    }

    // enum arrays load int32 elements — the array short_type_name is "ref"
    // (arrays are reference types) but the element is a valuetype (int32)
    if (type_info != NULL &&
        (type_info->attributes & il_typeinfo_attributes_enum)) {
        return "i4";
    }

    return emit_il_load_suffix(type_info);
}

static char* emit_il_array_element_store_suffix(il_typeinfo* type_info) {
    if (type_info != NULL &&
        (type_info->attributes & il_typeinfo_attributes_array) &&
        emit_il_array_dimension_count(type_info->use_type_name) > 1) {
        return "ref";
    }

    // enum arrays store int32 elements — the array short_type_name is "ref"
    // (arrays are reference types) but the element is a valuetype (int32)
    if (type_info != NULL &&
        (type_info->attributes & il_typeinfo_attributes_enum)) {
        return "i4";
    }

    return emit_il_store_suffix(type_info);
}

static il_typeinfo* emit_il_char_result_type(il_typeinfo_collection* globals) {
    static il_typeinfo char_type_info = { 0 };
    static int is_initialized = 0;

    (void)globals;

    if (is_initialized == 0) {
        char_type_info.kind = il_typeinfo_kind_builtin;
        strcpy_s(char_type_info.owner_name, sizeof(char_type_info.owner_name), "char");
        strcpy_s(char_type_info.short_type_name, sizeof(char_type_info.short_type_name), "u2");
        strcpy_s(char_type_info.use_type_name, sizeof(char_type_info.use_type_name), "char");
        strcpy_s(char_type_info.def_type_name, sizeof(char_type_info.def_type_name), "char");
        char_type_info.attributes = il_typeinfo_attributes_char;
        is_initialized = 1;
    }

    return &char_type_info;
}

static int emit_il_emit_string_first_char_or_zero(void) {
    char label_non_null[64] = { 0 };
    char label_has_char[64] = { 0 };
    char label_end[64] = { 0 };

    sprintf_s(label_non_null, sizeof(label_non_null), "string_non_null_%d", emit_il_label_counter++);
    sprintf_s(label_has_char, sizeof(label_has_char), "string_has_char_%d", emit_il_label_counter++);
    sprintf_s(label_end, sizeof(label_end), "string_char_end_%d", emit_il_label_counter++);

    emit_op_dup(&g_emit_ctx);
    emit_op_brtrue(&g_emit_ctx, label_non_null);
    emit_op_pop(&g_emit_ctx);
    emit_op_ldc_i4(&g_emit_ctx, 0);
    emit_op_br(&g_emit_ctx, label_end);

    fprintf(emit_output, "    %s:\n", label_non_null);
    emit_op_dup(&g_emit_ctx);
    emit_op_call(&g_emit_ctx, "instance int32 [mscorlib]System.String::get_Length()");
    emit_op_ldc_i4(&g_emit_ctx, 0);
    emit_op_cgt(&g_emit_ctx);
    emit_op_brtrue(&g_emit_ctx, label_has_char);
    emit_op_pop(&g_emit_ctx);
    emit_op_ldc_i4(&g_emit_ctx, 0);
    emit_op_br(&g_emit_ctx, label_end);

    fprintf(emit_output, "    %s:\n", label_has_char);
    emit_op_ldc_i4(&g_emit_ctx, 0);
    emit_op_call(&g_emit_ctx, "instance char [mscorlib]System.String::get_Chars(int32)");
    fprintf(emit_output, "    %s:\n", label_end);
    return 1;
}

static int emit_il_array_decay_to_pointer(il_typeinfo* type_info) {
    if (type_info == NULL || (type_info->attributes & il_typeinfo_attributes_array) == 0) {
        fprintf(stderr, "err: invalid array type info for decay\n");
        return 0;
    }

    fprintf(stderr, "err: array decay to pointer is not verifiable in IL for %s\n", type_info->use_type_name);
    return 0;
}

static int emit_il_default_return(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    if (strcmp(type_info->use_type_name, "void") == 0) {
        emit_op_ret(&g_emit_ctx);
        return 1;
    }

    if (type_info->attributes & il_typeinfo_attributes_string ||
        type_info->attributes & il_typeinfo_attributes_class ||
        type_info->attributes & il_typeinfo_attributes_delegate ||
        type_info->attributes & il_typeinfo_attributes_array) {
        emit_op_ldnull(&g_emit_ctx);
        emit_op_ret(&g_emit_ctx);
        return 1;
    }

    if (type_info->attributes & il_typeinfo_attributes_real) {
        const char* suffix = emit_il_constant_suffix(type_info);
        if (strcmp(suffix, "r4") == 0) {
            emit_op_ldc_r4(&g_emit_ctx, "0.0");
        } else {
            emit_op_ldc_r8(&g_emit_ctx, "0.0");
        }
        emit_op_ret(&g_emit_ctx);
        return 1;
    }

    emit_op_ldc_i4(&g_emit_ctx, 0);
    if (emit_il_conversion(type_info->attributes) != 1) {
        return 0;
    }
    emit_op_ret(&g_emit_ctx);
    return 1;
}

int emit_il_load(
    char* variable_name, 
    emit_il_load_store_modifier modifier, 
    il_typeinfo* type_info, 
    char* field_class_name) {
    // emit the load of the expression
    char is_address[2] = {0};
    char is_static[2] = {0};
    int emit_volatile_on_field = 0;
    int emit_volatile_on_indirect = 0;
    int emit_volatile_on_array = 0;

    if ((modifier & emit_il_load_store_modifier_address) != 0 &&
        (modifier & emit_il_load_store_modifier_byref_address) == 0 &&
        (type_info->attributes & (il_typeinfo_attributes_class |
                                  il_typeinfo_attributes_delegate |
                                  il_typeinfo_attributes_string |
                                  il_typeinfo_attributes_array)) != 0) {
        // Managed references are already represented as object references in IL.
        // Taking `&obj` for these cases should keep the reference rather than loading the address of the local slot.
        // Exception: byref_address means the caller needs a true managed pointer (e.g. for T** out-params).
    }
    else if ((modifier & (emit_il_load_store_modifier_dereference | emit_il_load_store_modifier_address)) &&
             (type_info->attributes & il_typeinfo_attributes_native_int) == 0 &&
             (type_info->attributes & il_typeinfo_attributes_byref) == 0) {
        strcpy_s(is_address, sizeof(is_address), "a");
    }
    if (type_info->attributes & il_typeinfo_attributes_static) strcpy_s(is_static, sizeof(is_static), "s");
    if (type_info->attributes & il_typeinfo_attributes_volatile) {
        if (modifier & emit_il_load_store_modifier_dereference) {
            emit_volatile_on_indirect = 1;
        }
        else if (type_info->attributes & il_typeinfo_attributes_array &&
                 modifier & emit_il_load_store_modifier_array_element) {
            emit_volatile_on_array = 1;
        }
        else if ((type_info->kind == il_typeinfo_kind_field || type_info->kind == il_typeinfo_kind_global) &&
                 (modifier & emit_il_load_store_modifier_address) == 0) {
            emit_volatile_on_field = 1;
        }
    }

    // specific load scenarios
    if (type_info->attributes & il_typeinfo_attributes_array && modifier & emit_il_load_store_modifier_array_element) {
        if (emit_volatile_on_array) emit_op_volatile(&g_emit_ctx);
        emit_op_ldelem(&g_emit_ctx, emit_il_array_element_load_suffix(type_info));
    }
    else if (type_info->kind == il_typeinfo_kind_arg) {
        // argument
        if (is_address[0] == 'a') {
            if (type_info->is_il_keyword) {
                char quoted_name[256];
                snprintf(quoted_name, sizeof(quoted_name), "'%s'", variable_name);
                emit_op_ldarga(&g_emit_ctx, quoted_name);
            } else {
                emit_op_ldarga(&g_emit_ctx, variable_name);
            }
        } else {
            if (type_info->is_il_keyword) {
                char quoted_name[256];
                snprintf(quoted_name, sizeof(quoted_name), "'%s'", variable_name);
                emit_op_ldarg(&g_emit_ctx, quoted_name);
            } else {
                emit_op_ldarg(&g_emit_ctx, variable_name);
            }
        }
    }
    else if (type_info->kind == il_typeinfo_kind_local) {
        // local
        if (is_address[0] == 'a') {
            if (type_info->is_il_keyword) {
                char quoted_name[256];
                snprintf(quoted_name, sizeof(quoted_name), "'%s'", variable_name);
                emit_op_ldloca(&g_emit_ctx, quoted_name);
            } else {
                emit_op_ldloca(&g_emit_ctx, variable_name);
            }
        } else {
            if (type_info->is_il_keyword) {
                char quoted_name[256];
                snprintf(quoted_name, sizeof(quoted_name), "'%s'", variable_name);
                emit_op_ldloc(&g_emit_ctx, quoted_name);
            } else {
                emit_op_ldloc(&g_emit_ctx, variable_name);
            }
        }
    }
    else if (type_info->kind == il_typeinfo_kind_field || type_info->kind == il_typeinfo_kind_global) {
        // field
        char field_spec[512];
        if (emit_volatile_on_field) emit_op_volatile(&g_emit_ctx);
        if (type_info->is_il_keyword) {
            snprintf(field_spec, sizeof(field_spec), "%s %s'%s'", type_info->use_type_name, field_class_name, variable_name);
        } else {
            snprintf(field_spec, sizeof(field_spec), "%s %s%s", type_info->use_type_name, field_class_name, variable_name);
        }
        if (is_address[0] == 'a') {
            // ldflda / ldsflda
            if (is_static[0] == 's') {
                emit_op_ldsflda(&g_emit_ctx, field_spec);
            } else {
                emit_op_ldflda(&g_emit_ctx, field_spec);
            }
        } else {
            if (is_static[0] == 's') {
                emit_op_ldsfld(&g_emit_ctx, field_spec);
            } else {
                emit_op_ldfld(&g_emit_ctx, field_spec);
            }
        }
    }
    else if (modifier & emit_il_load_store_modifier_dereference) {
        // handled below
    }
    else {
        // this should never execute
        fprintf(stderr, "err: failed to find type info for variable %s\n", variable_name);
        return 0;
    }

    // Byref parameters (T** mapped to T&) need an implicit dereference so the
    // rest of the emitter works with the inner reference (T) rather than the
    // managed pointer (T&).  Suppress when the caller already handles indirection
    // via the dereference, address, or byref_address modifiers.
    if ((type_info->attributes & il_typeinfo_attributes_byref) &&
        (type_info->kind == il_typeinfo_kind_arg) &&
        (modifier & (emit_il_load_store_modifier_dereference |
                     emit_il_load_store_modifier_address |
                     emit_il_load_store_modifier_byref_address)) == 0) {
        emit_op_ldind(&g_emit_ctx, "ref");
    }

    if (modifier & emit_il_load_store_modifier_dereference) {
        // load indirect from the variable on the stack
        if (emit_volatile_on_indirect) emit_op_volatile(&g_emit_ctx);
        emit_op_ldind(&g_emit_ctx, emit_il_load_suffix(type_info));
    }

    return 1;
}

int emit_il_store(
    char* variable_name, 
    emit_il_load_store_modifier modifier, 
    il_typeinfo* type_info, 
    char* field_class_name) {
    // emit the expression for the variable
    if (variable_name == NULL || type_info == NULL) {
        fprintf(emit_output, "    // invalid variable %s\n", variable_name);
        return 1;
    }
    char is_static[2] = {0};
    int emit_volatile_prefix = 0;
    if (type_info->attributes & il_typeinfo_attributes_static) strcpy_s(is_static, sizeof(is_static), "s");

    if ((type_info->attributes & il_typeinfo_attributes_volatile) &&
        ((modifier & emit_il_load_store_modifier_dereference) ||
         type_info->kind == il_typeinfo_kind_field ||
         type_info->kind == il_typeinfo_kind_global)) {
        emit_volatile_prefix = 1;
    }

    // store
    if (modifier & emit_il_load_store_modifier_dereference) {
        emit_il_comment("store through the destination pointer %s", variable_name);
        if (emit_volatile_prefix) emit_op_volatile(&g_emit_ctx);
        emit_op_stind(&g_emit_ctx, emit_il_store_suffix(type_info));
    }
    else if (type_info->attributes & il_typeinfo_attributes_array && modifier & emit_il_load_store_modifier_array_element) {
        // todo - what is not a numeric type? (ref - which should flow from type info)
        // todo - not all arrays are storing elements (may store the reference)
        emit_il_comment("store into array element %s", variable_name);
        if (emit_volatile_prefix) emit_op_volatile(&g_emit_ctx);
        emit_op_stelem(&g_emit_ctx, emit_il_array_element_store_suffix(type_info));
    }
    else if (type_info->kind == il_typeinfo_kind_arg) {
        // argument
        emit_il_comment("store into argument %s", variable_name);
        if (type_info->is_il_keyword) {
            char quoted_name[256];
            snprintf(quoted_name, sizeof(quoted_name), "'%s'", variable_name);
            emit_op_starg(&g_emit_ctx, quoted_name);
        }
        else {
            emit_op_starg(&g_emit_ctx, variable_name);
        }
    }
    else if (type_info->kind == il_typeinfo_kind_local) {
        // local
        emit_il_comment("store into local %s", variable_name);
        if (type_info->is_il_keyword) {
            char quoted_name[256];
            snprintf(quoted_name, sizeof(quoted_name), "'%s'", variable_name);
            emit_op_stloc(&g_emit_ctx, quoted_name);
        }
        else {
            emit_op_stloc(&g_emit_ctx, variable_name);
        }
    }
    else if (type_info->kind == il_typeinfo_kind_field || type_info->kind == il_typeinfo_kind_global) {
        // field
        emit_il_comment("store into %s %s%s", emit_il_storage_name(type_info), field_class_name != NULL ? field_class_name : "", variable_name);
        if (emit_volatile_prefix) emit_op_volatile(&g_emit_ctx);
        char field_spec[512];
        if (type_info->is_il_keyword) {
            snprintf(field_spec, sizeof(field_spec), "%s %s'%s'", type_info->use_type_name, field_class_name, variable_name);
        } else {
            snprintf(field_spec, sizeof(field_spec), "%s %s%s", type_info->use_type_name, field_class_name, variable_name);
        }
        if (is_static[0] == 's') {
            emit_op_stsfld(&g_emit_ctx, field_spec);
        } else {
            emit_op_stfld(&g_emit_ctx, field_spec);
        }
    }
    else {
        // should not happen
        fprintf(stderr, "err: unknown variable %s\n", variable_name);
        return 0;
    }

    return 1;
}

// Emits ldc.i4(1) widened to match the target type for inc/dec operations.
// For native_int: emits size_mul. For 64-bit: emits conv.i8/u8.
// Returns 1 on success, 0 on failure.
int emit_il_load_inc_dec_const(expression_def* expression, il_typeinfo* type_info) {
    emit_op_ldc_i4(&g_emit_ctx, 1);
    if (type_info->attributes & il_typeinfo_attributes_native_int) {
        if (emit_il_native_int_size_mul(expression, type_info, type_info) != 1) {
            return 0;
        }
    }
    else if (type_info->attributes & il_typeinfo_attributes_64bits) {
        emit_il_conversion(type_info->attributes);
    }
    return 1;
}

// Coerces the top-of-stack value to match a function parameter's numeric width.
// Only emits a conversion when both types are numeric and their widths differ.
// Returns 1 on success, 0 on failure.
int emit_il_coerce_arg(il_typeinfo* param_type, il_typeinfo* actual_type) {
    const il_typeinfo_attributes numeric_attr_mask =
        il_typeinfo_attributes_native_int |
        il_typeinfo_attributes_real |
        il_typeinfo_attributes_8bits |
        il_typeinfo_attributes_16bits |
        il_typeinfo_attributes_32bits |
        il_typeinfo_attributes_64bits |
        il_typeinfo_attributes_char |
        il_typeinfo_attributes_unsigned;

    if (param_type == NULL || actual_type == NULL) return 1;
    if ((param_type->attributes & numeric_attr_mask) == 0) return 1;
    if ((actual_type->attributes & numeric_attr_mask) == 0) return 1;
    if ((param_type->attributes & numeric_attr_mask) == (actual_type->attributes & numeric_attr_mask)) return 1;

    return emit_il_conversion(param_type->attributes);
}

typedef enum emit_il_modifier_action_enum {
    emit_il_modifier_action_none,
    emit_il_modifier_action_store,
    emit_il_modifier_action_error
} emit_il_modifier_action;

int emit_il_for_modifer(
    expression_def* expression, 
    il_typeinfo* type_info, 
    char* class_name) {
    emit_il_modifier_action action = emit_il_modifier_action_none;

    int is_instance_field_store = type_info->kind == il_typeinfo_kind_field &&
        (type_info->attributes & il_typeinfo_attributes_static) == 0 &&
        class_name[0] != '\0' &&
        !is_static_global_class(class_name);

    // emit the il and determine next step
    if (expression->modifier & expression_operand_modifier_not) {
        emit_op_ldc_i4(&g_emit_ctx, 0);
        emit_op_ceq(&g_emit_ctx);
        action = emit_il_modifier_action_none;
    }
    else if (expression->modifier & expression_operand_modifier_bitwise_not) {
        emit_op_not(&g_emit_ctx);
        action = emit_il_modifier_action_none;
    }
    else if (expression->modifier & expression_operand_modifier_pre_increment) {
        if ((type_info->attributes & il_typeinfo_attributes_string) != 0) {
            emit_op_ldc_i4(&g_emit_ctx, 1);
            emit_op_call(&g_emit_ctx, "instance string [mscorlib]System.String::Substring(int32)");
            emit_op_dup(&g_emit_ctx);
            action = emit_il_modifier_action_store;
            goto emit_il_modifier_done;
        }
        if (is_instance_field_store) {
            // Stack: [obj_ref, old_val] (obj_ref from dup before ldfld)
            // Compute new value in-place, save as expression result, stfld, restore
            if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
                return 0;
            }
            emit_op_add(&g_emit_ctx);
            // Stack: [obj_ref, new_val]
            emit_il_assignment_temp_store(type_info); // dup, box, stloc → [obj_ref, new_val]
            if (emit_il_store(expression->operand, emit_il_load_store_modifier_none, type_info, class_name) != 1) {
                fprintf(stderr, "err: failed to emit store for variable %s\n", expression->operand);
                return 0;
            }
            // Stack: [] — restore new_val as expression result
            emit_il_assignment_temp_restore(type_info);
            goto emit_il_modifier_done;
        }
        if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
            return 0;
        }
        emit_op_add(&g_emit_ctx);
        emit_op_dup(&g_emit_ctx);
        action = emit_il_modifier_action_store;
    }
    else if (expression->modifier & expression_operand_modifier_pre_decrement) {
        if ((type_info->attributes & il_typeinfo_attributes_string) != 0) {
            fprintf(stderr, "err: decrementing a managed string slice is not supported in IL; rewrite this to track an explicit integer index instead of moving the pointer backward\n");
            return 0;
        }
        if (is_instance_field_store) {
            if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
                return 0;
            }
            emit_op_sub(&g_emit_ctx);
            emit_il_assignment_temp_store(type_info);
            if (emit_il_store(expression->operand, emit_il_load_store_modifier_none, type_info, class_name) != 1) {
                fprintf(stderr, "err: failed to emit store for variable %s\n", expression->operand);
                return 0;
            }
            emit_il_assignment_temp_restore(type_info);
            goto emit_il_modifier_done;
        }
        if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
            return 0;
        }
        emit_op_sub(&g_emit_ctx);
        emit_op_dup(&g_emit_ctx);
        action = emit_il_modifier_action_store;
    }
    else if (expression->modifier & expression_operand_modifier_post_increment) {
        if ((type_info->attributes & il_typeinfo_attributes_string) != 0) {
            emit_op_dup(&g_emit_ctx);
            emit_op_ldc_i4(&g_emit_ctx, 1);
            emit_op_call(&g_emit_ctx, "instance string [mscorlib]System.String::Substring(int32)");
            action = emit_il_modifier_action_store;
            goto emit_il_modifier_done;
        }
        if (is_instance_field_store) {
            // Stack: [obj_ref, old_val] (obj_ref from dup before ldfld)
            // Save old value as expression result, compute new, stfld, restore
            emit_il_assignment_temp_store(type_info); // dup, box, stloc → [obj_ref, old_val]
            if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
                return 0;
            }
            emit_op_add(&g_emit_ctx);
            // Stack: [obj_ref, new_val] — stfld consumes both
            if (emit_il_store(expression->operand, emit_il_load_store_modifier_none, type_info, class_name) != 1) {
                fprintf(stderr, "err: failed to emit store for variable %s\n", expression->operand);
                return 0;
            }
            // Stack: [] — restore old_val as expression result
            emit_il_assignment_temp_restore(type_info);
            goto emit_il_modifier_done;
        }
        emit_op_dup(&g_emit_ctx);
        if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
            return 0;
        }
        emit_op_add(&g_emit_ctx);
        action = emit_il_modifier_action_store;
    }
    else if (expression->modifier & expression_operand_modifier_post_decrement) {
        if ((type_info->attributes & il_typeinfo_attributes_string) != 0) {
            fprintf(stderr, "err: decrementing a managed string slice is not supported in IL; rewrite this to track an explicit integer index instead of moving the pointer backward\n");
            return 0;
        }
        if (is_instance_field_store) {
            emit_il_assignment_temp_store(type_info);
            if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
                return 0;
            }
            emit_op_sub(&g_emit_ctx);
            if (emit_il_store(expression->operand, emit_il_load_store_modifier_none, type_info, class_name) != 1) {
                fprintf(stderr, "err: failed to emit store for variable %s\n", expression->operand);
                return 0;
            }
            emit_il_assignment_temp_restore(type_info);
            goto emit_il_modifier_done;
        }
        emit_op_dup(&g_emit_ctx);
        if (emit_il_load_inc_dec_const(expression, type_info) != 1) {
            return 0;
        }
        emit_op_sub(&g_emit_ctx);
        action = emit_il_modifier_action_store;
    }
    else if (expression->modifier & expression_operand_modifier_negate) {
        emit_op_neg(&g_emit_ctx);
        action = emit_il_modifier_action_none;
    }
    else if (expression->modifier & expression_operand_modifier_boolean_cast) {
        // nothing - not a concept in IL
        action = emit_il_modifier_action_none;
    }
    else if (expression->modifier & expression_operand_modifier_cast_dereference) {
        // todo - nothing?  this concept of a pointer to a pointer, etc. not relevant in IL
        action = emit_il_modifier_action_none;
    }
    else if (expression->modifier == expression_operand_modifier_none) {
        // no modifiers
        action = emit_il_modifier_action_none;
    }
    else if (expression->modifier & expression_operand_modifier_dereference || expression->modifier & expression_operand_modifier_addressof) {
        //handled in emit_il_load
        action = emit_il_modifier_action_none;
    }
    else {
        return 0;
    }

emit_il_modifier_done:
    // determine the action
    if (action == emit_il_modifier_action_none) {
        // nothing
    }
    else if (action == emit_il_modifier_action_store) {
        // store the value back to the variable - in the dereference case, always store back to the original
        if (emit_il_store(
                expression->operand, 
                emit_il_load_store_modifier_none, 
                type_info, 
                class_name) != 1) {
            fprintf(stderr, "err: failed to emit store for variable %s\n", expression->operand);
            return 0;
        }
    }

    return 1;
}

int emit_il_conversion(
    il_typeinfo_attributes attributes) {
    if (attributes == il_typeinfo_attributes_none) {
        // nothing
        return 1;
    }

    // Check shadow stack: if actual type already matches the target for
    // stack-stable types, skip the redundant conv instruction.
    // Only safe for types that occupy a full eval-stack slot (32/64/native/float).
    // Never skip for 8/16-bit (truncation) or char/class/string.
    emit_il_stack_entry* top = emit_il_stack_peek(&shadow_stack);
    if (top != NULL && top->attributes != il_typeinfo_attributes_none) {
        il_typeinfo_attributes actual = top->attributes;
        int skip = 0;

        if (attributes & il_typeinfo_attributes_native_int) {
            if (actual & il_typeinfo_attributes_native_int) skip = 1;
        }
        else if ((attributes & il_typeinfo_attributes_real) && (attributes & il_typeinfo_attributes_64bits)) {
            if ((actual & il_typeinfo_attributes_real) && (actual & il_typeinfo_attributes_64bits)) skip = 1;
        }
        else if ((attributes & il_typeinfo_attributes_real) && (attributes & il_typeinfo_attributes_32bits)) {
            if ((actual & il_typeinfo_attributes_real) && (actual & il_typeinfo_attributes_32bits)) skip = 1;
        }
        else if ((attributes & il_typeinfo_attributes_64bits) && !(attributes & il_typeinfo_attributes_real)) {
            if ((actual & il_typeinfo_attributes_64bits) && !(actual & il_typeinfo_attributes_real)) skip = 1;
        }
        else if ((attributes & il_typeinfo_attributes_32bits) &&
                 !(attributes & (il_typeinfo_attributes_8bits | il_typeinfo_attributes_16bits | il_typeinfo_attributes_real))) {
            // Target is plain int32/uint32 — skip if actual is also int32 category
            if ((actual & il_typeinfo_attributes_32bits) &&
                !(actual & (il_typeinfo_attributes_8bits | il_typeinfo_attributes_16bits |
                            il_typeinfo_attributes_real | il_typeinfo_attributes_native_int |
                            il_typeinfo_attributes_64bits))) skip = 1;
        }
        else if (attributes & il_typeinfo_attributes_enum) {
            // Enums map to int32 on CIL stack
            if ((actual & il_typeinfo_attributes_32bits) &&
                !(actual & (il_typeinfo_attributes_real | il_typeinfo_attributes_64bits |
                            il_typeinfo_attributes_native_int))) skip = 1;
        }

        if (skip) return 1;
    }

    if (attributes & il_typeinfo_attributes_native_int) {
        emit_op_conv(&g_emit_ctx, (attributes & il_typeinfo_attributes_unsigned) ? "u" : "i");
    }
    else if (attributes & il_typeinfo_attributes_real && attributes & il_typeinfo_attributes_32bits) {
        emit_op_conv(&g_emit_ctx, "r4");
    }
    else if (attributes & il_typeinfo_attributes_real && attributes & il_typeinfo_attributes_64bits) {
        emit_op_conv(&g_emit_ctx, "r8");
    }
    else if (attributes & il_typeinfo_attributes_8bits) {
        emit_op_conv(&g_emit_ctx, (attributes & il_typeinfo_attributes_unsigned) ? "u1" : "i1");
    }
    else if (attributes & il_typeinfo_attributes_16bits) {
        emit_op_conv(&g_emit_ctx, (attributes & il_typeinfo_attributes_unsigned) ? "u2" : "i2");
    }
    else if (attributes & il_typeinfo_attributes_32bits) {
        emit_op_conv(&g_emit_ctx, (attributes & il_typeinfo_attributes_unsigned) ? "u4" : "i4");
    }
    else if (attributes & il_typeinfo_attributes_64bits) {
        emit_op_conv(&g_emit_ctx, (attributes & il_typeinfo_attributes_unsigned) ? "u8" : "i8");
    }
    else if (attributes & il_typeinfo_attributes_char) {
        emit_op_conv(&g_emit_ctx, "u2");
    }
    else if (attributes & il_typeinfo_attributes_void) {
        return 1;
    }
    else if (attributes & il_typeinfo_attributes_enum) {
        emit_op_conv(&g_emit_ctx, (attributes & il_typeinfo_attributes_unsigned) ? "u4" : "i4");
    }
    else if (attributes & il_typeinfo_attributes_class) {
        fprintf(stderr, "err: class casts are not supported in il\n");
        return 0;
    }
    else {
        fprintf(stderr, "err: unknown type info attribute %d\n", attributes);
        return 0;
    }

    return 1;
}

int emit_il_array_size(
    variable_def* variable, 
    il_typeinfo* type_info, 
    int index, 
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals) {
    // arrays in the ast may have no size information and that needs to be inferred from the initialization expression
    if (variable == NULL || type_info == NULL || variable->array_sizes == NULL || index < 0 || index >= variable->array_sizes->length) {
        fprintf(stderr, "err: invalid variable or type info or index %d\n", index);
        return 0;
    }

    // get the size expression
    expression_def* size = list_get(variable->array_sizes, index);

    // check if there is no size infomration
    if (size == NULL || (size->kind == expression_kind_constant && (size->operand == NULL || strlen(size->operand) == 0))) {
        // try to infer the size from the initialization expression
        if (variable->initialization_expression != NULL && 
            variable->initialization_expression->array_details != NULL &&
            variable->initialization_expression->array_details->length > 0) {
            // only single dimensional arrays may omit the bound in C declarations; emit the
            // inferred initializer length as the allocation size for the IL newarr instruction.
            emit_op_ldc_i4(&g_emit_ctx, variable->initialization_expression->array_details->length);
            return 1;
        }
    }

    // no information to infer array size
    if (size == NULL) {
        fprintf(stderr, "err: no size information for array variable %s\n", variable->name);
        return 0;
    }

    // use the expression
    if (emit_il_expression(size, type_info, locals, globals, expression_extension_array_size) == 0) {
        return 0;
    }

    return 1;
}

typedef enum array_init_location_enum {
    array_init_location_none,
    array_init_location_static_field,
    array_init_location_instance_field,
    array_init_location_local
} array_init_location_enum;

int emit_il_array_location_load(
    char* opcode,
    variable_def* variable,
    il_typeinfo* type_info,
    char* class_name,
    array_init_location_enum location) {
    if (opcode == NULL || variable == NULL || type_info == NULL || class_name == NULL) {
        return 0;
    }

    if (location == array_init_location_local) {
        char quoted_name[256];
        if (type_info->is_il_keyword) {
            snprintf(quoted_name, sizeof(quoted_name), "'%s'", variable->name);
        } else {
            snprintf(quoted_name, sizeof(quoted_name), "%s", variable->name);
        }
        emit_op_ldloc(&g_emit_ctx, quoted_name);
    }
    else {
        char field_spec[512];
        if (type_info->is_il_keyword) {
            snprintf(field_spec, sizeof(field_spec), "%s %s'%s'", type_info->use_type_name, class_name, variable->name);
        } else {
            snprintf(field_spec, sizeof(field_spec), "%s %s%s", type_info->use_type_name, class_name, variable->name);
        }
        if (strcmp(opcode, "ldsfld") == 0) {
            emit_op_ldsfld(&g_emit_ctx, field_spec);
        } else {
            emit_op_ldfld(&g_emit_ctx, field_spec);
        }
    }

    return 1;
}

static void emit_il_array_load_this(array_init_location_enum location) {
    if (location == array_init_location_instance_field) {
        emit_op_ldarg(&g_emit_ctx, "0");
    } else {
        emit_op_nop(&g_emit_ctx);
    }
}

static void emit_il_array_store(
    variable_def* variable,
    il_typeinfo* type_info,
    char* class_name,
    array_init_location_enum location) {
    if (location == array_init_location_local) {
        char name[256];
        if (type_info->is_il_keyword) {
            snprintf(name, sizeof(name), "'%s'", variable->name);
        } else {
            snprintf(name, sizeof(name), "%s", variable->name);
        }
        emit_op_stloc(&g_emit_ctx, name);
    } else {
        char field_spec[512];
        if (type_info->is_il_keyword) {
            snprintf(field_spec, sizeof(field_spec), "%s %s'%s'", type_info->use_type_name, class_name, variable->name);
        } else {
            snprintf(field_spec, sizeof(field_spec), "%s %s%s", type_info->use_type_name, class_name, variable->name);
        }
        if (location == array_init_location_static_field) {
            emit_op_stsfld(&g_emit_ctx, field_spec);
        } else {
            emit_op_stfld(&g_emit_ctx, field_spec);
        }
    }
}

int emit_il_array_initialize(
    variable_def* variable, 
    il_typeinfo* type_info, 
    char* class_name, 
    array_init_location_enum location, 
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals) {
    if (variable == NULL || type_info == NULL || class_name == NULL) {
        return 0;
    }

    // get a clean version of the array type without the rank
    char array_type_name[128];
    il_typeinfo* element_type_info = emit_il_array_index_result_type(type_info, globals);
    strcpy_s(array_type_name, sizeof(array_type_name), type_info->use_type_name);
    // strip the array rank suffix (e.g., "char[]" to "char")
    for (int array_rank_index = 0; array_type_name[array_rank_index] != '\0'; array_rank_index++) {
        if (array_type_name[array_rank_index] == '[') { array_type_name[array_rank_index] = '\0'; break; }
    }
    int array_label_id = 0;
    if (location == array_init_location_local) {
        array_label_id = emit_il_label_counter;
        emit_il_label_counter++;
    }

    // depending on where this variable is being initialized, the ld* and st* need to change
    char ld_this[8] = {0};
    char ld[8] = {0};
    char st[8] = {0};
    if (location == array_init_location_static_field) {
        // static fields use nop and stsfld
        strcpy_s(ld_this, sizeof(ld_this), "nop");
        strcpy_s(ld, sizeof(ld), "ldsfld");
        strcpy_s(st, sizeof(st), "stsfld");
    }
    else if (location == array_init_location_instance_field) {
        // instance fields use ldarg.0 and stfld
        strcpy_s(ld_this, sizeof(ld_this), "ldarg.0");
        strcpy_s(ld, sizeof(ld), "ldfld");
        strcpy_s(st, sizeof(st), "stfld");
    }
    else if (location == array_init_location_local) {
        // local variables use ldloc and stloc
        strcpy_s(ld_this, sizeof(ld_this), "nop");
        strcpy_s(ld, sizeof(ld), "ldloc");
        strcpy_s(st, sizeof(st), "stloc");
    }
    else {
        // should not happen
        fprintf(stderr, "err: unknown array init location %d\n", location);
        return 0;
    }

    // emit the il
    if (variable->array_sizes->length == 1) {
        // emit the code to load this, create the array, and store in the field

        // <array_name> = new <type>[<size>];
        emit_il_array_load_this(location);
        if (emit_il_array_size(variable, type_info, 0, locals, globals) == 0) {
            fprintf(stderr, "err: failed to emit array size expression\n");
            return 0;
        }
        emit_op_newarr(&g_emit_ctx, array_type_name);
        emit_il_array_store(variable, type_info, class_name, location);

        if (element_type_info != NULL &&
            (element_type_info->attributes & il_typeinfo_attributes_class) != 0 &&
            (element_type_info->attributes & il_typeinfo_attributes_string) == 0 &&
            (element_type_info->attributes & il_typeinfo_attributes_array) == 0 &&
            strcmp(array_type_name, "object") != 0) {
            char loop_name[128] = { 0 };
            char ctor_type_name[128] = { 0 };
            if (location == array_init_location_local) {
                sprintf_s(loop_name, sizeof(loop_name), "IL_ctor_init_%s_%d", variable->name, array_label_id);
            }
            else {
                sprintf_s(loop_name, sizeof(loop_name), "IL_ctor_init_%s", variable->name);
            }
            strcpy_s(ctor_type_name, sizeof(ctor_type_name), array_type_name);
            if (strncmp(ctor_type_name, "class ", 6) == 0 ||
                strncmp(ctor_type_name, "valuetype ", 10) == 0) {
                char sliced_name[128] = { 0 };
                slice_type_name_only(ctor_type_name, sliced_name, sizeof(sliced_name));
                strcpy_s(ctor_type_name, sizeof(ctor_type_name), sliced_name);
            }

            emit_op_ldc_i4(&g_emit_ctx, 0);
            emit_op_stloc(&g_emit_ctx, "V_0");
            fprintf(emit_output, "%s:\n", loop_name);

            emit_il_array_load_this(location);
            if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
                return 0;
            }
            emit_op_ldloc(&g_emit_ctx, "V_0");
            {
                char ctor_sig[256];
                snprintf(ctor_sig, sizeof(ctor_sig), "instance void %s::.ctor()", ctor_type_name);
                emit_op_newobj(&g_emit_ctx, ctor_sig);
            }
            emit_op_stelem_ref(&g_emit_ctx);

            emit_op_ldloc(&g_emit_ctx, "V_0");
            emit_op_ldc_i4(&g_emit_ctx, 1);
            emit_op_add(&g_emit_ctx);
            emit_op_stloc(&g_emit_ctx, "V_0");

            emit_op_ldloc(&g_emit_ctx, "V_0");
            emit_il_array_load_this(location);
            if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
                return 0;
            }
            emit_op_ldlen(&g_emit_ctx);
            emit_op_clt(&g_emit_ctx);
            emit_op_brtrue(&g_emit_ctx, loop_name);
        }
    }
    else if (variable->array_sizes->length == 2) {
        // emit the code to load this, create the array, and store in the field

        // <array_name> = new <type>[<size>][];
        emit_il_array_load_this(location);
        if (emit_il_array_size(variable, type_info, 0, locals, globals) == 0) {
            fprintf(stderr, "err: failed to emit array size expression\n");
            return 0;
        }
        {
            char newarr_type[128];
            snprintf(newarr_type, sizeof(newarr_type), "%s[]", array_type_name);
            emit_op_newarr(&g_emit_ctx, newarr_type);
        }
        emit_il_array_store(variable, type_info, class_name, location);

        // emit the loop to initialize all the elements in this array
        char loop_name[128] = { 0 };
        if (location == array_init_location_local) {
            sprintf_s(loop_name, sizeof(loop_name), "IL_ctor_init_%s_outer_%d", variable->name, array_label_id);
        }
        else {
            sprintf_s(loop_name, sizeof(loop_name), "IL_ctor_init_%s_outer", variable->name);
        }

        // i = 0
        emit_op_ldc_i4(&g_emit_ctx, 0); // i = 0
        emit_op_stloc(&g_emit_ctx, "V_0");

        // while (i < array.Length)
        fprintf(emit_output, "%s:\n", loop_name);

        // array[i] = new <type>[<size>]
        emit_il_array_load_this(location);
        if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
            return 0;
        }
        emit_op_ldloc(&g_emit_ctx, "V_0");
        if (emit_il_array_size(variable, type_info, 1, locals, globals) == 0) {
            fprintf(stderr, "err: failed to emit array size expression\n");
            return 0;
        }
        emit_op_newarr(&g_emit_ctx, array_type_name);
        emit_op_stelem_ref(&g_emit_ctx); // array[i] = new <type>[]

        // i += 1
        emit_op_ldloc(&g_emit_ctx, "V_0");
        emit_op_ldc_i4(&g_emit_ctx, 1);
        emit_op_add(&g_emit_ctx);
        emit_op_stloc(&g_emit_ctx, "V_0");

        // i < array.Length
        emit_op_ldloc(&g_emit_ctx, "V_0");
        emit_il_array_load_this(location);
        if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
            return 0;
        }
        emit_op_ldlen(&g_emit_ctx);
        emit_op_clt(&g_emit_ctx);
        emit_op_brtrue(&g_emit_ctx, loop_name);
    }
    else if (variable->array_sizes->length == 3) {
        // emit the code to load this, create the array, and store in the field

        // <array_name> = new <type>[<size>][][];
        emit_il_array_load_this(location);
        if (emit_il_array_size(variable, type_info, 0, locals, globals) == 0) {
            fprintf(stderr, "err: failed to emit array size expression\n");
            return 0;
        }
        {
            char newarr_type[128];
            snprintf(newarr_type, sizeof(newarr_type), "%s[][]", array_type_name);
            emit_op_newarr(&g_emit_ctx, newarr_type);
        }
        emit_il_array_store(variable, type_info, class_name, location);

        // emit the loop to initialize all the elements in this array
        char outer_loop_name[128] = { 0 };
        char inner_loop_name[128] = { 0 };
        if (location == array_init_location_local) {
            sprintf_s(outer_loop_name, sizeof(outer_loop_name), "IL_ctor_init_%s_outer_%d", variable->name, array_label_id);
            sprintf_s(inner_loop_name, sizeof(inner_loop_name), "IL_ctor_init_%s_inner_%d", variable->name, array_label_id);
        }
        else {
            sprintf_s(outer_loop_name, sizeof(outer_loop_name), "IL_ctor_init_%s_outer", variable->name);
            sprintf_s(inner_loop_name, sizeof(inner_loop_name), "IL_ctor_init_%s_inner", variable->name);
        }

        // i = 0
        emit_op_ldc_i4(&g_emit_ctx, 0); // i = 0
        emit_op_stloc(&g_emit_ctx, "V_0");

        // j = 0
        emit_op_ldc_i4(&g_emit_ctx, 0); // j = 0
        emit_op_stloc(&g_emit_ctx, "V_1");

        // while (i < array.Length)
        fprintf(emit_output, "%s:\n", outer_loop_name);

        // array[i] = new <type>[<size>][];
        emit_il_array_load_this(location);
        if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
            return 0;
        }
        emit_op_ldloc(&g_emit_ctx, "V_0");  // i
        if (emit_il_array_size(variable, type_info, 1, locals, globals) == 0) {
            fprintf(stderr, "err: failed to emit array size expression\n");
            return 0;
        }
        {
            char newarr_type[128];
            snprintf(newarr_type, sizeof(newarr_type), "%s[]", array_type_name);
            emit_op_newarr(&g_emit_ctx, newarr_type);
        }
        emit_op_stelem_ref(&g_emit_ctx); // array[i] = new <type>[][]

        // j = 0
        emit_op_ldc_i4(&g_emit_ctx, 0); // j = 0
        emit_op_stloc(&g_emit_ctx, "V_1");

        // while (j < array[i].Length)
        fprintf(emit_output, "%s:\n", inner_loop_name);

        // array[i][j] = new <type>[<size>];
        emit_il_array_load_this(location);
        if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
            return 0;
        }
        emit_op_ldloc(&g_emit_ctx, "V_0"); // i
        emit_op_ldelem_ref(&g_emit_ctx);
        emit_op_ldloc(&g_emit_ctx, "V_1"); // j
        if (emit_il_array_size(variable, type_info, 2, locals, globals) == 0) {
            fprintf(stderr, "err: failed to emit array size expression\n");
            return 0;
        }
        emit_op_newarr(&g_emit_ctx, array_type_name);
        emit_op_stelem_ref(&g_emit_ctx); // array[i][j] = new <type>[]

        // j += 1
        emit_op_ldloc(&g_emit_ctx, "V_1"); // j += 1
        emit_op_ldc_i4(&g_emit_ctx, 1);
        emit_op_add(&g_emit_ctx);
        emit_op_stloc(&g_emit_ctx, "V_1");

        // j < array[i].Length
        emit_op_ldloc(&g_emit_ctx, "V_1"); // j
        emit_il_array_load_this(location);
        if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
            return 0;
        }
        emit_op_ldloc(&g_emit_ctx, "V_0"); // i
        emit_op_ldelem_ref(&g_emit_ctx);
        emit_op_ldlen(&g_emit_ctx);
        emit_op_clt(&g_emit_ctx);
        emit_op_brtrue(&g_emit_ctx, inner_loop_name);

        // i += 1
        emit_op_ldloc(&g_emit_ctx, "V_0"); // i
        emit_op_ldc_i4(&g_emit_ctx, 1);
        emit_op_add(&g_emit_ctx);
        emit_op_stloc(&g_emit_ctx, "V_0");

        // i < array.Length
        emit_op_ldloc(&g_emit_ctx, "V_0");
        emit_il_array_load_this(location);
        if (emit_il_array_location_load(ld, variable, type_info, class_name, location) != 1) {
            return 0;
        }
        emit_op_ldlen(&g_emit_ctx);
        emit_op_clt(&g_emit_ctx);
        emit_op_brtrue(&g_emit_ctx, outer_loop_name);
    }
    else {
        fprintf(stderr, "err: no support for more dimensions - %d\n", variable->array_sizes->length);
        return 0;
    }

    return 1;
}

int emit_il_array_default_values(
    expression_def* expression, 
    il_typeinfo* type_info, 
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals) {
    if (expression == NULL || type_info == NULL) {
        fprintf(stderr, "err: invalid array details or type info\n");
        return 0;
    }

    // set up for load/store
    char class_name[128] = {0};
    if (type_info->kind == il_typeinfo_kind_global) {
        strcpy_s(class_name, sizeof(class_name), "Global::");
    }

    // resolve the element type for this array
    il_typeinfo* element_type_info = emit_il_array_index_result_type(type_info, globals);
    int element_is_class = element_type_info != NULL &&
        (element_type_info->attributes & il_typeinfo_attributes_class) != 0 &&
        (element_type_info->attributes & il_typeinfo_attributes_array) == 0;

    // emit the array initialization code
    for(int i=0; i< expression->array_details->length; i++) {
        // load variable
        if (emit_il_load(type_info->owner_name, emit_il_load_store_modifier_array, type_info, class_name) != 1) {
            fprintf(stderr, "err: failed to emit array element load\n");
            return 0;
        }

        // load index
        emit_op_ldc_i4(&g_emit_ctx, i);

        // value which is an expression
        expression_def* size = list_get(expression->array_details, i);

        if (size != NULL &&
            size->kind == expression_kind_array_initialization &&
            element_is_class) {
            // struct element in an array of structs: emit newobj + field init
            if (emit_il_class_initializer(size, element_type_info, locals, globals) != 1) {
                fprintf(stderr, "err: failed to emit struct array element %d for %s\n", i, type_info->owner_name);
                return 0;
            }
        }
        else {
            if (size != NULL &&
                size->kind == expression_kind_array_initialization &&
                emit_il_array_dimension_count(type_info->use_type_name) > 1) {
                fprintf(stderr, "err: nested array element initializers are not yet verifiable in IL for %s\n", type_info->owner_name);
                return 0;
            }

            if (emit_il_expression(size, element_type_info, locals, globals, expression_extension_array_size) == NULL) {
                fprintf(stderr, "err: failed to emit array element expression\n");
                return 0;
            }
        }

        // store
        if (emit_il_store(type_info->owner_name, emit_il_load_store_modifier_array_element, type_info, class_name) != 1) {
            fprintf(stderr, "err: failed to emit array element store\n");
            return 0;
        }
    }

    return 1;
}

int emit_il_array_index(
    expression_def* expression, 
    il_typeinfo* operand_type_info, 
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals) {
    // emit the index
    if (expression->array_details == NULL || expression->array_details->length == 0) return 1;

    if (expression->array_details->length > 1) {
        fprintf(stderr, "err: multidimensional array indexing is not verifiable in IL for %s\n", expression->operand);
        return 0;
    }

    // emit this expression as the index
    // Use int32 type for the index expression so that variable names matching
    // struct field names resolve as locals/params rather than class fields.
    il_typeinfo* index_type_info = il_typeinfo_lookup(globals, "int32");
    if (index_type_info == NULL) {
        index_type_info = operand_type_info;
    }
    for(int i=0; i< expression->array_details->length; i++) {
        // index
        expression_def* array_index = (expression_def*)list_get(expression->array_details, i);
        emit_il_comment("evaluate index %d for %s", i, expression->operand);
        il_typeinfo* actual_index_type = emit_il_expression(array_index, index_type_info, locals, globals, expression_extension_none);
        if (actual_index_type == NULL) {
            fprintf(stderr, "err: failed to emit array index for variable %s\n", expression->operand);
            return 0;
        }

        // Array/string indexing requires int32.  Convert if the index expression
        // produced a wider type (e.g. uint64 from strlen).
        if (actual_index_type != NULL && index_type_info != NULL &&
            (actual_index_type->attributes & (il_typeinfo_attributes_64bits | il_typeinfo_attributes_native_int)) != 0 &&
            (index_type_info->attributes & il_typeinfo_attributes_32bits) != 0) {
            emit_il_conversion(index_type_info->attributes);
        }

        if (i < expression->array_details->length - 1) {
            // load the array element which is an array
            emit_il_comment("step into nested array dimension %d of %s", i, expression->operand);
            emit_op_ldelem_ref(&g_emit_ctx);
        }
    }

    return 1;
}

static int emit_il_array_has_explicit_or_inferable_size(variable_def* variable) {
    if (variable == NULL || variable->array_sizes == NULL || variable->array_sizes->length == 0) {
        return 0;
    }

    for (int i = 0; i < variable->array_sizes->length; i++) {
        expression_def* size = list_get(variable->array_sizes, i);
        if (size == NULL ||
            (size->kind == expression_kind_constant &&
             (size->operand == NULL || strlen(size->operand) == 0))) {
            if (variable->initialization_expression == NULL) {
                return 0;
            }
        }
    }

    return 1;
}

static int emit_il_is_valid_malloc_target(il_typeinfo* expected_type_info) {
    if (expected_type_info == NULL) {
        return 0;
    }

    if ((expected_type_info->attributes & (il_typeinfo_attributes_8bits |
                                           il_typeinfo_attributes_16bits |
                                           il_typeinfo_attributes_32bits |
                                           il_typeinfo_attributes_64bits |
                                           il_typeinfo_attributes_real |
                                           il_typeinfo_attributes_char |
                                           il_typeinfo_attributes_native_int |
                                           il_typeinfo_attributes_delegate |
                                           il_typeinfo_attributes_void)) != 0) {
        return 0;
    }

    return (expected_type_info->attributes & (il_typeinfo_attributes_class |
                                              il_typeinfo_attributes_array |
                                              il_typeinfo_attributes_string)) != 0;
}

static int emit_il_type_size_bytes(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    if (type_info->attributes & (il_typeinfo_attributes_class |
                                 il_typeinfo_attributes_delegate |
                                 il_typeinfo_attributes_string |
                                 il_typeinfo_attributes_array)) {
        return 8;
    }
    if (type_info->attributes & il_typeinfo_attributes_char) {
        // C sizeof(char) is 1 even though the IL storage type is System.Char.
        return 1;
    }
    if (type_info->attributes & il_typeinfo_attributes_8bits) {
        return 1;
    }
    if (type_info->attributes & il_typeinfo_attributes_16bits) {
        return 2;
    }
    if (type_info->attributes & il_typeinfo_attributes_32bits) {
        return 4;
    }
    if (type_info->attributes & il_typeinfo_attributes_64bits) {
        return 8;
    }
    if (type_info->attributes & (il_typeinfo_attributes_native_int |
                                 il_typeinfo_attributes_string |
                                 il_typeinfo_attributes_delegate |
                                 il_typeinfo_attributes_class)) {
        return (int)sizeof(void*);
    }

    return 0;
}

static int emit_il_managed_allocation_from_size(
    il_typeinfo* expected_type_info,
    il_typeinfo_collection* globals) {
    if (expected_type_info == NULL) {
        return 0;
    }

    if ((expected_type_info->attributes & il_typeinfo_attributes_string) != 0) {
        emit_op_pop(&g_emit_ctx);
        emit_op_ldstr(&g_emit_ctx, "");
        return 1;
    }

    if ((expected_type_info->attributes & il_typeinfo_attributes_array) != 0) {
        char base_type_name[128] = { 0 };
        il_typeinfo* element_type_info = emit_il_array_index_result_type(expected_type_info, globals);
        int element_size = emit_il_type_size_bytes(element_type_info);

        if (element_size <= 0) {
            fprintf(stderr, "err: failed to determine element size for managed array allocation of %s\n", expected_type_info->use_type_name);
            return 0;
        }

        emit_il_array_base_type_name(expected_type_info, base_type_name, sizeof(base_type_name));
        emit_il_comment("convert the requested byte count into a managed array length for %s", expected_type_info->use_type_name);
        emit_il_conversion(il_typeinfo_attributes_32bits);
        if (element_size > 1) {
            emit_op_ldc_i4(&g_emit_ctx, element_size);
            emit_op_div(&g_emit_ctx);
        }
        emit_op_newarr(&g_emit_ctx, base_type_name);
        return 1;
    }

    if ((expected_type_info->attributes & il_typeinfo_attributes_class) != 0) {
        emit_il_comment("allocate a managed object for %s", expected_type_info->use_type_name);
        emit_op_pop(&g_emit_ctx);
        {
            char ctor_sig[256];
            snprintf(ctor_sig, sizeof(ctor_sig), "instance void %s::.ctor()", expected_type_info->use_type_name);
            emit_op_newobj(&g_emit_ctx, ctor_sig);
        }
        return 1;
    }

    return 0;
}

static int emit_il_sizeof_expression(
    expression_def* expression,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    il_typeinfo* type_info = NULL;

    if (expression == NULL || globals == NULL) {
        return 0;
    }

    // handle member access (e.g. sizeof(copy->owner_name))
    if (expression->operator != NULL && is_member_access_operator(expression->operator)) {
        // lookup_type_info_by_expression may resolve field types for member access
        il_typeinfo* field_type_info = lookup_type_info_by_expression(expression, locals, globals);
        if (field_type_info != NULL) {
            type_info = field_type_info;
        }
        // fallback: resolve the member chain explicitly
        if (type_info == NULL && expression->operand != NULL) {
            il_typeinfo* owner_type_info = locals != NULL ? il_typeinfo_lookup(locals, expression->operand) : NULL;
            if (owner_type_info == NULL) {
                owner_type_info = il_typeinfo_lookup(globals, expression->operand);
            }
            if (owner_type_info != NULL) {
                il_typeinfo* field = resolve_member_chain_target(
                    globals, owner_type_info, expression, NULL, 0, NULL, 0);
                if (field != NULL) {
                    type_info = field;
                }
            }
        }
    }

    // handle subscript on a known-dimension array: sizeof(arr[idx])
    // Look up the base variable to get stored dimension info, then compute
    // the sub-array element count from the remaining dimensions.
    if (type_info == NULL &&
        expression->operand != NULL &&
        expression->array_details != NULL &&
        expression->array_details->length > 0) {
        il_typeinfo* base_type = locals != NULL
            ? il_typeinfo_lookup(locals, expression->operand) : NULL;
        if (base_type == NULL) {
            base_type = il_typeinfo_lookup(globals, expression->operand);
        }
        if (base_type != NULL &&
            (base_type->attributes & il_typeinfo_attributes_array) != 0 &&
            base_type->array_dimension_count > 1 &&
            expression->array_details->length < base_type->array_dimension_count) {
            // compute product of remaining dimensions after stripping indexed ones
            int subscript_count = expression->array_details->length;
            int remaining_count = 1;
            for (int d = subscript_count; d < base_type->array_dimension_count; d++) {
                remaining_count *= base_type->array_dimensions[d];
            }
            if (remaining_count > 0) {
                // find the leaf (non-array) element type
                il_typeinfo* leaf = base_type;
                while ((leaf->attributes & il_typeinfo_attributes_array) != 0) {
                    il_typeinfo* inner = emit_il_array_index_result_type(leaf, globals);
                    if (inner == NULL) break;
                    leaf = inner;
                }
                int leaf_size = emit_il_type_size_bytes(leaf);
                if (leaf_size > 0) {
                    return remaining_count * leaf_size;
                }
            }
        }
    }

    if (type_info == NULL) {
        type_info = lookup_type_info_by_expression(expression, locals, globals);
    }
    if (type_info == NULL && expression->operand != NULL) {
        type_info = il_typeinfo_lookup(globals, expression->operand);
    }
    if (type_info == NULL && expression->operand != NULL) {
        type_info = locals != NULL ? il_typeinfo_lookup(locals, expression->operand) : NULL;
    }
    if (type_info == NULL) {
        return 0;
    }

    if ((type_info->attributes & il_typeinfo_attributes_array) != 0) {
        int element_count = il_typeinfo_array_element_count(type_info);
        if (element_count > 0) {
            // find the leaf (non-array) element type for correct multi-dim sizeof
            il_typeinfo* leaf = type_info;
            while ((leaf->attributes & il_typeinfo_attributes_array) != 0) {
                il_typeinfo* inner = emit_il_array_index_result_type(leaf, globals);
                if (inner == NULL) break;
                leaf = inner;
            }
            int leaf_size = emit_il_type_size_bytes(leaf);
            if (leaf_size > 0) {
                return element_count * leaf_size;
            }
        }
        // char[] parameters without fixed dimensions: sizeof(ptr) = pointer size
        return 8;
    }

    return emit_il_type_size_bytes(type_info);
}

static int emit_il_emit_boxed_argument_array(
    list* function_parameters,
    int start_index,
    int argument_count,
    const char* function_name,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    if (function_parameters == NULL || argument_count < 0) {
        return 0;
    }

    emit_op_ldc_i4(&g_emit_ctx, argument_count);
    emit_op_newarr(&g_emit_ctx, "object");

    for (int i = 0; i < argument_count; i++) {
        expression_def* argument_expression = (expression_def*)list_get(function_parameters, start_index + i);
        il_typeinfo* argument_type_info = NULL;
        il_typeinfo* temporary_argument_type_info = NULL;

        if (argument_expression == NULL) {
            return 0;
        }

        emit_il_comment("capture managed shim argument %d for %s", start_index + i, function_name);
        emit_op_dup(&g_emit_ctx);
        emit_op_ldc_i4(&g_emit_ctx, i);

        argument_type_info = lookup_type_info_by_expression(argument_expression, locals, globals);
        if (argument_type_info == NULL) {
            argument_type_info = infer_managed_varargs_argument_type(argument_expression, globals);
        }
        if (argument_type_info == NULL) {
            temporary_argument_type_info = il_typeinfo_parse_il_typeinfo(NULL, "int32");
            argument_type_info = temporary_argument_type_info;
        }

        argument_type_info = emit_il_expression(argument_expression, argument_type_info, locals, globals, expression_extension_none);
        if (argument_type_info == NULL) {
            if (temporary_argument_type_info != NULL) {
                il_typeinfo_destroy(temporary_argument_type_info);
            }
            return 0;
        }

        if (emit_il_box_argument_for_varargs(argument_type_info) != 1) {
            if (temporary_argument_type_info != NULL) {
                il_typeinfo_destroy(temporary_argument_type_info);
            }
            return 0;
        }

        if (temporary_argument_type_info != NULL) {
            il_typeinfo_destroy(temporary_argument_type_info);
        }
        emit_op_stelem_ref(&g_emit_ctx);
    }

    return 1;
}

// Resolve the leaf field type for a member access expression chain (e.g., define->init_expr->operand → string)
// This looks up the owner variable, resolves its class definition from globals to find children,
// then walks the member chain to the final field.
static il_typeinfo* resolve_member_access_leaf_type(
    expression_def* expr,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    il_typeinfo* owner_type_info = NULL;

    if (expr == NULL || expr->operator == NULL || !is_member_access_operator(expr->operator) || expr->right == NULL) {
        return NULL;
    }

    if (expr->kind == expression_kind_operator && expr->left != NULL) {
        owner_type_info = lookup_type_info_by_expression(expr->left, locals, globals);
    } else if (expr->kind == expression_kind_variable && expr->operand != NULL) {
        owner_type_info = locals != NULL ? il_typeinfo_lookup(locals, expr->operand) : NULL;
        if (owner_type_info == NULL) {
            owner_type_info = il_typeinfo_lookup(globals, expr->operand);
        }
    }

    if (owner_type_info == NULL || expr->right->operand == NULL) {
        return NULL;
    }

    // Resolve the class definition (with children) from globals
    il_typeinfo* owner_class_info = resolve_owner_type_info(globals, owner_type_info);
    if (owner_class_info == NULL || owner_class_info->children == NULL) {
        return NULL;
    }

    // Walk the member chain to the leaf field
    expression_def* cursor = expr->right;
    il_typeinfo* resolved_owner = owner_class_info;
    while (cursor != NULL) {
        il_typeinfo* field_info = il_typeinfo_lookup_child(resolved_owner, cursor->operand);
        if (field_info == NULL) {
            return NULL;
        }
        if (cursor->operator != NULL && is_member_access_operator(cursor->operator) && cursor->right != NULL) {
            il_typeinfo* next_owner = field_info;
            if (next_owner->children == NULL) {
                next_owner = il_typeinfo_lookup(globals, field_info->use_type_name);
            }
            if (next_owner == NULL) return field_info;
            resolved_owner = next_owner;
            cursor = cursor->right;
        } else {
            return field_info;
        }
    }
    return NULL;
}

static il_typeinfo* emit_il_infer_call_argument_type(
    expression_def* argument_expression,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    il_typeinfo* argument_type_info = NULL;

    if (argument_expression == NULL) {
        return NULL;
    }

    if (argument_expression->operator != NULL &&
        is_member_access_operator(argument_expression->operator)) {
        argument_type_info = resolve_member_access_leaf_type(argument_expression, locals, globals);
    }
    if (argument_type_info == NULL) {
        argument_type_info = lookup_type_info_by_expression(argument_expression, locals, globals);
    }
    if (argument_type_info == NULL) {
        argument_type_info = infer_managed_varargs_argument_type(argument_expression, globals);
    }
    return argument_type_info;
}

static int emit_il_type_signature_equals(il_typeinfo* left, il_typeinfo* right) {
    char left_name[128] = { 0 };
    char right_name[128] = { 0 };

    if (left == NULL || right == NULL) {
        return 0;
    }

    return strcmp(
        emit_il_signature_type_name(left, left_name, sizeof(left_name)),
        emit_il_signature_type_name(right, right_name, sizeof(right_name))) == 0;
}

static int emit_il_type_is_numeric(il_typeinfo* type_info) {
    if (type_info == NULL) {
        return 0;
    }

    return (type_info->attributes & (il_typeinfo_attributes_char |
                                     il_typeinfo_attributes_native_int |
                                     il_typeinfo_attributes_real |
                                     il_typeinfo_attributes_8bits |
                                     il_typeinfo_attributes_16bits |
                                     il_typeinfo_attributes_32bits |
                                     il_typeinfo_attributes_64bits)) != 0;
}

static int emit_il_score_pal_function_type_for_call(
    il_typeinfo* function_type_info,
    expression_def* expression,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    int score = 0;

    if (function_type_info == NULL ||
        function_type_info->children == NULL ||
        expression == NULL ||
        expression->function_parameters == NULL ||
        function_type_info->children->length != expression->function_parameters->length) {
        return -1;
    }

    for (int i = 0; i < expression->function_parameters->length; i++) {
        il_typeinfo* expected_type_info = (il_typeinfo*)list_get(function_type_info->children, i);
        expression_def* argument_expression = (expression_def*)list_get(expression->function_parameters, i);
        il_typeinfo* actual_type_info = emit_il_infer_call_argument_type(argument_expression, locals, globals);

        if (expected_type_info == NULL) {
            return -1;
        }
        if (actual_type_info == NULL) {
            score += 1;
            continue;
        }
        if (emit_il_type_signature_equals(expected_type_info, actual_type_info) != 0) {
            score += 4;
            continue;
        }
        if (emit_il_type_is_numeric(expected_type_info) != 0 &&
            emit_il_type_is_numeric(actual_type_info) != 0) {
            score += 2;
            continue;
        }
        if (is_managed_reference_type(expected_type_info) != 0 &&
            is_managed_reference_type(actual_type_info) != 0) {
            score += 1;
            continue;
        }
        return -1;
    }

    return score;
}

static il_typeinfo* emit_il_lookup_best_pal_function_type_for_call(
    const char* function_name,
    expression_def* expression,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    const char* method_prefix = ".method public hidebysig static ";
    size_t method_prefix_length = strlen(".method public hidebysig static ");
    il_typeinfo* best_function_type_info = NULL;
    int best_score = -1;

    if (function_name == NULL || function_name[0] == '\0' ||
        expression == NULL ||
        globals == NULL ||
        pal_path == NULL) {
        return NULL;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return NULL;
    }

    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        const char* signature = strstr(line, method_prefix);
        size_t sig_len = 0;
        size_t param_idx = 0;
        size_t param_end_idx = 0;
        size_t method_start_idx = 0;
        size_t return_end_idx = 0;
        char return_type_name[EMIT_IL_PAL_TYPE_NAME_CAPACITY] = { 0 };
        char parameter_list[EMIT_IL_PAL_PARAMETER_LIST_CAPACITY] = { 0 };
        char name_pattern[EMIT_IL_PAL_NAME_PATTERN_CAPACITY] = { 0 };
        il_typeinfo* candidate_function_type_info = NULL;
        size_t function_name_length = 0;
        int found_paren = 0;
        int found_close = 0;
        int score = -1;

        if (signature == NULL) {
            continue;
        }

        sig_len = strlen(signature);
        sprintf_s(name_pattern, EMIT_IL_PAL_NAME_PATTERN_CAPACITY, " %s(", function_name);
        if (strstr(line, name_pattern) == NULL) {
            continue;
        }

        for (size_t si = method_prefix_length; si < sig_len; si++) {
            if (signature[si] == '(') {
                param_idx = si;
                found_paren = 1;
                break;
            }
        }
        if (found_paren == 0) {
            continue;
        }

        for (size_t si = param_idx + 1; si < sig_len; si++) {
            if (signature[si] == ')') {
                param_end_idx = si;
                found_close = 1;
                break;
            }
        }
        if (found_close == 0) {
            continue;
        }

        method_start_idx = param_idx;
        while (method_start_idx > 0 && emit_il_is_space(signature[method_start_idx - 1]) == 0) {
            method_start_idx--;
        }

        function_name_length = strlen(function_name);
        if (param_idx - method_start_idx != function_name_length) {
            continue;
        }

        return_end_idx = method_start_idx;
        while (return_end_idx > method_prefix_length && emit_il_is_space(signature[return_end_idx - 1]) != 0) {
            return_end_idx--;
        }

        if (return_end_idx <= method_prefix_length ||
            return_end_idx - method_prefix_length >= EMIT_IL_PAL_TYPE_NAME_CAPACITY) {
            continue;
        }

        emit_il_copy_trimmed_text_range(
            signature,
            method_prefix_length,
            return_end_idx - method_prefix_length,
            return_type_name,
            EMIT_IL_PAL_TYPE_NAME_CAPACITY);
        if (param_end_idx > param_idx + 1) {
            emit_il_copy_trimmed_text_range(
                signature,
                param_idx + 1,
                param_end_idx - param_idx - 1,
                parameter_list,
                EMIT_IL_PAL_PARAMETER_LIST_CAPACITY);
        }

        candidate_function_type_info = emit_il_create_pal_function_type(function_name, return_type_name, parameter_list, globals);
        if (candidate_function_type_info == NULL) {
            continue;
        }

        score = emit_il_score_pal_function_type_for_call(candidate_function_type_info, expression, locals, globals);
        if (score > best_score) {
            if (best_function_type_info != NULL) {
                il_typeinfo_destroy(best_function_type_info);
            }
            best_function_type_info = candidate_function_type_info;
            best_score = score;
        }
        else {
            il_typeinfo_destroy(candidate_function_type_info);
        }
    }

    fclose(pal_file);
    return best_function_type_info;
}

static int emit_il_parse_pal_string_dest_capacity_index(const char* annotation) {
    if (annotation == NULL) {
        return -1;
    }

    // Keep this literal-only: dynamic char[] search patterns select different PAL overloads when self-compiled.
    if (strstr(annotation, "capacity=0") != NULL) return 0;
    if (strstr(annotation, "capacity=1") != NULL) return 1;
    if (strstr(annotation, "capacity=2") != NULL) return 2;
    if (strstr(annotation, "capacity=3") != NULL) return 3;
    if (strstr(annotation, "capacity=4") != NULL) return 4;
    if (strstr(annotation, "capacity=5") != NULL) return 5;
    if (strstr(annotation, "capacity=6") != NULL) return 6;
    if (strstr(annotation, "capacity=7") != NULL) return 7;
    if (strstr(annotation, "capacity=8") != NULL) return 8;
    if (strstr(annotation, "capacity=9") != NULL) return 9;

    return -1;
}

static int emit_il_lookup_pal_string_dest_capacity_index(const char* function_name) {
    const char* pal_path = emit_source_il_get_pal_path();
    FILE* pal_file = NULL;
    char line[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    char pending_annotation[EMIT_IL_PAL_SCAN_LINE_CAPACITY] = { 0 };
    int has_pending_annotation = 0;

    if (function_name == NULL || function_name[0] == '\0' || pal_path == NULL) {
        return -1;
    }

    pal_file = fopen(pal_path, "rb");
    if (pal_file == NULL) {
        return -1;
    }

    // Capacity belongs to the PAL overload annotation, not to an emitter-side function-name table.
    while (fgets(line, (size_t)EMIT_IL_PAL_SCAN_LINE_CAPACITY, pal_file) != NULL) {
        const char* annotation = strstr(line, "@string-dest:");
        if (annotation != NULL) {
            strcpy_s(pending_annotation, sizeof(pending_annotation), annotation);
            has_pending_annotation = 1;
            continue;
        }

        if (has_pending_annotation != 0) {
            const char* signature = strstr(line, ".method");
            if (signature != NULL) {
                char name_pattern[256] = { 0 };
                sprintf_s(name_pattern, sizeof(name_pattern), " %s(", function_name);
                if (strstr(line, name_pattern) != NULL && strstr(line, "(char[]") != NULL) {
                    fclose(pal_file);
                    return emit_il_parse_pal_string_dest_capacity_index(pending_annotation);
                }
                has_pending_annotation = 0;
            }
        }
    }

    fclose(pal_file);
    return -1;
}

// Generic handler for PAL functions annotated with @string-dest: default or modify.
// Creates a temp char[] buffer, optionally prefills it (modify mode), calls the
// PAL's char[] overload, converts the result back to string, and stores it.
static il_typeinfo* emit_il_string_dest_via_temp(
    const char* function_name,
    expression_def* expression,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals,
    int mode) {
    il_typeinfo* int_type_info = emit_il_get_or_register_type(globals, "int32", "int32");
    il_typeinfo* object_type_info = emit_il_get_or_register_type(globals, "object", "object");
    il_typeinfo* return_type_info = emit_il_lookup_pal_return_type(function_name, globals);
    char param_types[512] = { 0 };
    char normalized_return_type_name[128] = { 0 };
    char normalized_argument_type_name[128] = { 0 };
    char buf_local_name[64] = { 0 };
    char size_local_name[64] = { 0 };
    int temp_id = 0;
    int capacity_arg_index = -1;

    if (expression == NULL || expression->function_parameters == NULL ||
        expression->function_parameters->length < 1) {
        return NULL;
    }
    if (return_type_info == NULL) return_type_info = int_type_info;

    expression_def* dest_arg = (expression_def*)list_get(expression->function_parameters, 0);
    if (dest_arg == NULL) return NULL;

    // Resolve destination type
    il_typeinfo* dest_leaf_type = NULL;
    int is_member_access = 0;

    if (dest_arg->operator != NULL && is_member_access_operator(dest_arg->operator)) {
        dest_leaf_type = resolve_member_access_leaf_type(dest_arg, locals, globals);
        if (dest_leaf_type == NULL) {
            dest_leaf_type = lookup_type_info_by_expression(dest_arg, locals, globals);
        }
        is_member_access = 1;
    }
    else if (dest_arg->kind == expression_kind_variable && dest_arg->operand != NULL) {
        dest_leaf_type = lookup_type_info_by_expression(dest_arg, locals, globals);
    }
    else {
        return NULL;
    }

    if (dest_leaf_type == NULL || (dest_leaf_type->attributes & il_typeinfo_attributes_string) == 0) {
        return NULL;
    }

    temp_id = emit_il_string_dest_temp_counter++;
    sprintf_s(buf_local_name, sizeof(buf_local_name), "__sd_buf_%d", temp_id);
    capacity_arg_index = emit_il_lookup_pal_string_dest_capacity_index(function_name);
    if (capacity_arg_index >= expression->function_parameters->length) {
        capacity_arg_index = -1;
    }
    if (capacity_arg_index >= 0) {
        sprintf_s(size_local_name, sizeof(size_local_name), "__sd_size_%d", temp_id);
    }

    emit_il_comment("%s on managed string via temp char[] (%s mode)",
        function_name,
        mode == 2 ? "modify" : "default");

    // Declare temp locals mid-method (ILASM merges multiple .locals init blocks)
    fputs("    .locals init (char[] ", emit_output);
    fputs(buf_local_name, emit_output);
    if (capacity_arg_index >= 0) {
        fputs(", uint64 ", emit_output);
        fputs(size_local_name, emit_output);
    }
    fprintf(emit_output, ")\n");

    if (capacity_arg_index >= 0) {
        expression_def* size_arg = (expression_def*)list_get(expression->function_parameters, capacity_arg_index);
        il_typeinfo* size_type = lookup_type_info_by_expression(size_arg, locals, globals);
        il_typeinfo* actual_size_type = NULL;
        if (size_type == NULL) {
            size_type = infer_managed_varargs_argument_type(size_arg, globals);
        }
        if (size_type == NULL) {
            size_type = int_type_info;
        }
        actual_size_type = emit_il_expression(size_arg, size_type, locals, globals, expression_extension_none);
        if (actual_size_type == NULL) {
            fprintf(stderr, "err: failed to emit size arg %d for %s via temp char[]\n", capacity_arg_index, function_name);
            return NULL;
        }
        // Reuse the same capacity value for allocation and the PAL call so large CTIO text is not truncated.
        emit_op_conv(&g_emit_ctx, "u8");
        emit_op_stloc(&g_emit_ctx, size_local_name);
        emit_op_ldloc(&g_emit_ctx, size_local_name);
        emit_il_conversion(il_typeinfo_attributes_32bits);
    }
    else {
        emit_op_ldc_i4(&g_emit_ctx, 524288);
    }
    emit_op_newarr(&g_emit_ctx, "[mscorlib]System.Char");
    emit_op_stloc(&g_emit_ctx, buf_local_name);

    // For modify mode: prefill temp with current dest string content
    if (mode == 2) {  // EMIT_IL_STRING_DEST_MODIFY
        if (is_member_access) {
            emit_il_expression(dest_arg, dest_leaf_type, locals, globals, expression_extension_none);
        } else {
            emit_il_load(dest_arg->operand, emit_il_load_store_modifier_none, dest_leaf_type, "");
        }
        emit_op_ldloc(&g_emit_ctx, buf_local_name);
        emit_op_call(&g_emit_ctx, "int32 PALIL::copy_string_to_buffer(string, char[])");
        emit_op_pop(&g_emit_ctx);
    }

    // Push temp char[] as first argument
    emit_op_ldloc(&g_emit_ctx, buf_local_name);
    strcpy_s(param_types, sizeof(param_types), "char[]");

    // Emit remaining arguments (1..N) and build signature types
    for (int i = 1; i < expression->function_parameters->length; i++) {
        expression_def* arg = (expression_def*)list_get(expression->function_parameters, i);
        il_typeinfo* arg_type = lookup_type_info_by_expression(arg, locals, globals);
        il_typeinfo* sig_type = NULL;
        il_typeinfo* actual_type = NULL;

        if (i == capacity_arg_index) {
            arg_type = emit_il_get_or_register_type(globals, "uint64", "uint64");
            sig_type = arg_type;
            actual_type = arg_type;
            emit_op_ldloc(&g_emit_ctx, size_local_name);
        }
        else {
            if (arg != NULL && arg->operator != NULL && is_member_access_operator(arg->operator)) {
                sig_type = resolve_member_access_leaf_type(arg, locals, globals);
            }
            if (arg_type == NULL) {
                arg_type = infer_managed_varargs_argument_type(arg, globals);
            }
            if (arg_type == NULL) {
                arg_type = int_type_info != NULL ? int_type_info : object_type_info;
            }
            if (sig_type == NULL) {
                sig_type = arg_type;
            }
            actual_type = emit_il_expression(arg, arg_type, locals, globals, expression_extension_none);
            if (actual_type == NULL) {
                fprintf(stderr, "err: failed to emit arg %d for %s via temp char[]\n", i, function_name);
                return NULL;
            }
        }

        // Reconcile string ↔ char[] mismatch between actual stack type and signature type
        if (sig_type != NULL && actual_type != NULL) {
            if ((sig_type->attributes & il_typeinfo_attributes_string) != 0 &&
                (actual_type->attributes & il_typeinfo_attributes_array) != 0 &&
                (actual_type->attributes & il_typeinfo_attributes_char) != 0) {
                char call_sig[256];
                snprintf(call_sig, sizeof(call_sig), "string %s::char_buffer_to_string(char[])", EMIT_IL_PAL_NAME);
                emit_op_call(&g_emit_ctx, call_sig);
                actual_type = sig_type;
            }
            else if ((sig_type->attributes & il_typeinfo_attributes_array) != 0 &&
                     (sig_type->attributes & il_typeinfo_attributes_char) != 0 &&
                     (actual_type->attributes & il_typeinfo_attributes_string) != 0) {
                emit_op_call(&g_emit_ctx, "char[] PALIL::string_to_char_buffer(string)");
                actual_type = sig_type;
            }
        }

        // Emit numeric conversion when actual stack type differs from signature type
        {
            emit_il_coerce_arg(sig_type, actual_type);
        }
        strcat_s(param_types, sizeof(param_types), ", ");
        strcat_s(param_types, sizeof(param_types),
            emit_il_signature_type_name(sig_type, normalized_argument_type_name,
                sizeof(normalized_argument_type_name)));
    }

    // Call PAL's char[] overload
    memset(normalized_return_type_name, 0, sizeof(normalized_return_type_name));
    {
        char call_sig[512];
        char return_type_buffer[128] = { 0 };
        const char* signature_return_type = emit_il_signature_type_name(return_type_info, normalized_return_type_name,
            sizeof(normalized_return_type_name));
        strcpy_s(return_type_buffer, sizeof(return_type_buffer), signature_return_type);
        if (emit_il_build_method_call_signature(
                call_sig,
                sizeof(call_sig),
                return_type_buffer,
                EMIT_IL_PAL_NAME,
                function_name,
                param_types) != 1) {
            fprintf(stderr, "err: failed to build PAL call signature for %s\n", function_name);
            return NULL;
        }
        emit_op_call(&g_emit_ctx, call_sig);
    }

    if ((return_type_info->attributes & il_typeinfo_attributes_void) == 0) {
        emit_op_pop(&g_emit_ctx);
    }

    // Convert temp char[] back to string and store into destination
    if (is_member_access) {
        char class_name[128] = { 0 };
        il_typeinfo* leaf_type = NULL;
        char* leaf_name = NULL;
        il_typeinfo* root_type = NULL;
        int is_operator_dest = 0;

        if (dest_arg->kind == expression_kind_variable && dest_arg->operand != NULL) {
            root_type = locals != NULL ? il_typeinfo_lookup(locals, dest_arg->operand) : NULL;
            if (root_type == NULL) root_type = il_typeinfo_lookup(globals, dest_arg->operand);
        }
        else if (dest_arg->kind == expression_kind_operator && dest_arg->left != NULL) {
            root_type = lookup_type_info_by_expression(dest_arg->left, locals, globals);
            is_operator_dest = 1;
        }
        if (root_type == NULL) return NULL;

        il_typeinfo* owner_class = resolve_owner_type_info(globals, root_type);
        if (owner_class == NULL || owner_class->children == NULL) return NULL;

        // Pre-validate the entire field chain before emitting any IL
        {
            expression_def* check_cursor = dest_arg->right;
            il_typeinfo* check_owner = owner_class;
            int chain_valid = 1;
            while (check_cursor != NULL) {
                il_typeinfo* check_field = il_typeinfo_lookup_child(check_owner, check_cursor->operand);
                if (check_field == NULL) { chain_valid = 0; break; }
                if (check_cursor->operator != NULL && is_member_access_operator(check_cursor->operator) && check_cursor->right != NULL) {
                    il_typeinfo* check_next = resolve_owner_type_info(globals, check_field);
                    if (check_next == NULL || check_next->children == NULL) { chain_valid = 0; break; }
                    check_owner = check_next;
                    check_cursor = check_cursor->right;
                } else {
                    break;
                }
            }
            if (!chain_valid) return NULL;
        }

        // Now safe to emit IL — chain is fully validated
        if (is_operator_dest) {
            emit_il_expression(dest_arg->left, root_type, locals, globals, expression_extension_none);
        } else {
            emit_il_load(dest_arg->operand, emit_il_load_store_modifier_none, root_type, "");
        }

        expression_def* cursor = dest_arg->right;
        il_typeinfo* resolved_owner = owner_class;

        while (cursor != NULL) {
            il_typeinfo* field_info = il_typeinfo_lookup_child(resolved_owner, cursor->operand);
            if (field_info == NULL) return NULL;

            if (cursor->operator != NULL &&
                is_member_access_operator(cursor->operator) &&
                cursor->right != NULL) {
                sprintf_s(class_name, sizeof(class_name), "%s::", resolved_owner->use_type_name);
                emit_il_load(cursor->operand, emit_il_load_store_modifier_none, field_info, class_name);
                il_typeinfo* next_owner = resolve_owner_type_info(globals, field_info);
                if (next_owner == NULL) return NULL;
                resolved_owner = next_owner;
                cursor = cursor->right;
            }
            else {
                leaf_type = field_info;
                leaf_name = (field_info->owner_name != NULL && field_info->owner_name[0] != '\0')
                    ? field_info->owner_name : cursor->operand;
                sprintf_s(class_name, sizeof(class_name), "%s::", resolved_owner->use_type_name);
                break;
            }
        }
        if (leaf_type == NULL) return NULL;

        emit_op_ldloc(&g_emit_ctx, buf_local_name);
        emit_op_call(&g_emit_ctx, "string PALIL::char_buffer_to_string(char[])");
        emit_il_store(leaf_name, emit_il_load_store_modifier_none, leaf_type, class_name);
    }
    else {
        if (dest_leaf_type->attributes & il_typeinfo_attributes_byref) {
            // Byref params need: push managed pointer, push value, stind.ref
            emit_il_load(dest_arg->operand, emit_il_load_store_modifier_byref_address, dest_leaf_type, "");
            emit_op_ldloc(&g_emit_ctx, buf_local_name);
            emit_op_call(&g_emit_ctx, "string PALIL::char_buffer_to_string(char[])");
            emit_op_stind(&g_emit_ctx, "ref");
        }
        else {
            emit_op_ldloc(&g_emit_ctx, buf_local_name);
            emit_op_call(&g_emit_ctx, "string PALIL::char_buffer_to_string(char[])");
            emit_il_store(dest_arg->operand, emit_il_load_store_modifier_none, dest_leaf_type, "");
        }
    }

    // Most string-destination PAL calls are used for their side effect. Push a
    // success-shaped default when the C expression consumes the return value.
    if ((return_type_info->attributes & il_typeinfo_attributes_void) == 0) {
        emit_op_ldc_i4(&g_emit_ctx, 0);
        if ((return_type_info->attributes & il_typeinfo_attributes_64bits) != 0 ||
            (return_type_info->attributes & il_typeinfo_attributes_native_int) != 0) {
            emit_il_conversion(return_type_info->attributes);
        }
    }
    return return_type_info;
}

// Handles snprintf/sprintf_s with a string-typed destination and format args.
// Converts the C format string at runtime via PALIL::format_printf and
// calls System.String::Format to produce the formatted result, then stores
// it into the destination as an assignment.
static il_typeinfo* emit_il_string_dest_format_op(
    const char* function_name,
    expression_def* expression,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    il_typeinfo* int_type_info = emit_il_get_or_register_type(globals, "int32", "int32");
    il_typeinfo* uint64_type_info = emit_il_get_or_register_type(globals, "uint64", "uint64");
    il_typeinfo* string_type_info = emit_il_get_or_register_type(globals, "string", "string");
    int arg_count = 0;
    int format_arg_count = 0;

    if (expression == NULL || expression->function_parameters == NULL) {
        return NULL;
    }

    arg_count = expression->function_parameters->length;
    if (arg_count < 3) return NULL;
    format_arg_count = arg_count - 3;

    expression_def* dest_arg = (expression_def*)list_get(expression->function_parameters, 0);
    expression_def* size_arg = (expression_def*)list_get(expression->function_parameters, 1);
    expression_def* fmt_arg = (expression_def*)list_get(expression->function_parameters, 2);

    if (dest_arg == NULL || fmt_arg == NULL) {
        return NULL;
    }

    // Determine destination type
    il_typeinfo* dest_leaf_type = NULL;
    int is_member_access = 0;

    if (dest_arg->operator != NULL && is_member_access_operator(dest_arg->operator)) {
        dest_leaf_type = resolve_member_access_leaf_type(dest_arg, locals, globals);
        is_member_access = 1;
    }
    else if (dest_arg->kind == expression_kind_variable && dest_arg->operand != NULL) {
        dest_leaf_type = lookup_type_info_by_expression(dest_arg, locals, globals);
    }
    else {
        return NULL;
    }

    if (dest_leaf_type == NULL || (dest_leaf_type->attributes & il_typeinfo_attributes_string) == 0) {
        return NULL;
    }

    emit_il_comment("%s on managed string -> format(%d args) + assign", function_name, format_arg_count);

    // Evaluate and discard size
    if (size_arg != NULL) {
        emit_il_expression(size_arg, uint64_type_info, locals, globals, expression_extension_none);
        emit_op_pop(&g_emit_ctx);
    }

    // Load parent chain for member access store (before building formatted value)
    char class_name[128] = {0};
    il_typeinfo* leaf_type = NULL;
    char* leaf_name = NULL;
    expression_def* leaf_cursor = NULL;

    if (is_member_access) {
        il_typeinfo* root_type = NULL;
        if (dest_arg->kind != expression_kind_variable || dest_arg->operand == NULL) {
            return NULL;
        }

        root_type = locals != NULL ? il_typeinfo_lookup(locals, dest_arg->operand) : NULL;
        if (root_type == NULL) {
            root_type = il_typeinfo_lookup(globals, dest_arg->operand);
        }
        if (root_type == NULL) return NULL;

        emit_il_load(dest_arg->operand, emit_il_load_store_modifier_none, root_type, "");

        il_typeinfo* owner_class = resolve_owner_type_info(globals, root_type);
        if (owner_class == NULL) return NULL;

        expression_def* cursor = dest_arg->right;
        il_typeinfo* resolved_owner = owner_class;

        while (cursor != NULL) {
            il_typeinfo* field_info = il_typeinfo_lookup_child(resolved_owner, cursor->operand);
            if (field_info == NULL) return NULL;

            if (cursor->operator != NULL &&
                is_member_access_operator(cursor->operator) &&
                cursor->right != NULL) {
                sprintf_s(class_name, sizeof(class_name), "%s::", resolved_owner->use_type_name);
                emit_il_load(cursor->operand, emit_il_load_store_modifier_none, field_info, class_name);
                il_typeinfo* next_owner = resolve_owner_type_info(globals, field_info);
                if (next_owner == NULL) return NULL;
                resolved_owner = next_owner;
                cursor = cursor->right;
            }
            else {
                leaf_type = field_info;
                leaf_name = (field_info->owner_name != NULL && field_info->owner_name[0] != '\0')
                    ? field_info->owner_name : cursor->operand;
                leaf_cursor = cursor;
                sprintf_s(class_name, sizeof(class_name), "%s::", resolved_owner->use_type_name);
                break;
            }
        }
        if (leaf_type == NULL) return NULL;
    }

    // Evaluate format string and convert C format to .NET format
    if (emit_il_expression(fmt_arg, string_type_info, locals, globals, expression_extension_none) == NULL) {
        return NULL;
    }
    emit_op_call(&g_emit_ctx, "string PALIL::format_printf(string)");

    if (format_arg_count == 0) {
        // No format args — the converted format string IS the result
    }
    else if (format_arg_count == 1) {
        // One format arg — use String.Format(string, object)
        expression_def* arg0 = (expression_def*)list_get(expression->function_parameters, 3);
        il_typeinfo* arg0_type = lookup_type_info_by_expression(arg0, locals, globals);
        if (arg0_type == NULL) arg0_type = string_type_info;

        if (emit_il_expression(arg0, arg0_type, locals, globals, expression_extension_none) == NULL) {
            return NULL;
        }

        // Box value types for the object parameter
        if ((arg0_type->attributes & (il_typeinfo_attributes_class |
                                       il_typeinfo_attributes_string |
                                       il_typeinfo_attributes_array |
                                       il_typeinfo_attributes_delegate)) == 0) {
            emit_op_box(&g_emit_ctx, arg0_type->use_type_name);
        }
        emit_op_call(&g_emit_ctx, "string [mscorlib]System.String::Format(string, object)");
    }
    else {
        // Multiple format args — build object[] array
        emit_op_ldc_i4(&g_emit_ctx, format_arg_count);
        emit_op_newarr(&g_emit_ctx, "[mscorlib]System.Object");

        for (int i = 0; i < format_arg_count; i++) {
            emit_op_dup(&g_emit_ctx);
            emit_op_ldc_i4(&g_emit_ctx, i);
            expression_def* arg = (expression_def*)list_get(expression->function_parameters, 3 + i);
            il_typeinfo* arg_type = lookup_type_info_by_expression(arg, locals, globals);
            if (arg_type == NULL) arg_type = string_type_info;

            if (emit_il_expression(arg, arg_type, locals, globals, expression_extension_none) == NULL) {
                return NULL;
            }

            if ((arg_type->attributes & (il_typeinfo_attributes_class |
                                          il_typeinfo_attributes_string |
                                          il_typeinfo_attributes_array |
                                          il_typeinfo_attributes_delegate)) == 0) {
                emit_op_box(&g_emit_ctx, arg_type->use_type_name);
            }
            emit_op_stelem_ref(&g_emit_ctx);
        }
        emit_op_call(&g_emit_ctx, "string [mscorlib]System.String::Format(string, object[])");
    }

    // Store the formatted result into the destination
    if (is_member_access) {
        emit_il_store(leaf_name, emit_il_load_store_modifier_none, leaf_type, class_name);
    }
    else {
        emit_il_store(dest_arg->operand, emit_il_load_store_modifier_none, dest_leaf_type, "");
    }

    emit_op_ldc_i4(&g_emit_ctx, 0);
    return int_type_info;
}

static il_typeinfo* emit_il_emit_passthrough_pal_call(
    expression_def* expression,
    il_typeinfo* return_type_info,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    char param_types[512] = { 0 };
    char normalized_return_type_name[128] = { 0 };
    char normalized_argument_type_name[128] = { 0 };
    il_typeinfo* int_type_info = emit_il_get_or_register_type(globals, "int32", "int32");
    il_typeinfo* object_type_info = emit_il_get_or_register_type(globals, "object", "object");
    il_typeinfo* pal_function_type_info = NULL;

    if (expression == NULL || expression->operand == NULL || expression->function_parameters == NULL || return_type_info == NULL) {
        return NULL;
    }

    pal_function_type_info = emit_il_lookup_best_pal_function_type_for_call(expression->operand, expression, locals, globals);

    for (int i = 0; i < expression->function_parameters->length; i++) {
        expression_def* argument_expression = (expression_def*)list_get(expression->function_parameters, i);
        il_typeinfo* argument_type_info = lookup_type_info_by_expression(argument_expression, locals, globals);
        il_typeinfo* signature_type_info = NULL;

        // For member access arguments, resolve the leaf field type for the call signature
        // (e.g., define->name should produce 'string' not 'variable_def_struct')
        if (argument_expression != NULL && argument_expression->operator != NULL &&
            is_member_access_operator(argument_expression->operator)) {
            signature_type_info = resolve_member_access_leaf_type(argument_expression, locals, globals);
        }
        if (pal_function_type_info != NULL &&
            pal_function_type_info->children != NULL &&
            i < pal_function_type_info->children->length) {
            il_typeinfo* pal_parameter_info = (il_typeinfo*)list_get(pal_function_type_info->children, i);
            if (pal_parameter_info != NULL) {
                signature_type_info = pal_parameter_info;
                argument_type_info = pal_parameter_info;
            }
        }

        if (argument_type_info == NULL) {
            argument_type_info = infer_managed_varargs_argument_type(argument_expression, globals);
        }
        if (argument_type_info == NULL) {
            argument_type_info = int_type_info != NULL ? int_type_info : object_type_info;
        }
        if (signature_type_info == NULL) {
            signature_type_info = argument_type_info;
        }
        il_typeinfo* actual_type_info = emit_il_expression(argument_expression, argument_type_info, locals, globals, expression_extension_none);
        if (actual_type_info == NULL) {
            fprintf(stderr, "err: failed to emit argument %d for external PAL call %s\n",
                i,
                expression->operand != NULL ? expression->operand : "<call>");
            if (pal_function_type_info != NULL) {
                il_typeinfo_destroy(pal_function_type_info);
            }
            return NULL;
        }

        // Emit numeric conversion when the actual stack type (from emit_il_expression)
        // differs from the signature type.  This handles cases like sizeof() which puts
        // int32 on the stack but the inferred signature type is uint64 (size_t).
        {
            emit_il_coerce_arg(signature_type_info, actual_type_info);
        }

        // When the expression-tree type (signature_type_info) is a reference type
        // but the actual stack type is a value type (or vice versa), prefer the
        // actual stack type for the call signature.  This fixes ternary arguments
        // where lookup_type_info_by_expression resolves the condition's variable
        // type (e.g. string from char*) instead of the ternary arm types (char).
        {
            int sig_is_ref = (signature_type_info->attributes & (il_typeinfo_attributes_class | il_typeinfo_attributes_string)) != 0;
            int actual_is_ref = (actual_type_info->attributes & (il_typeinfo_attributes_class | il_typeinfo_attributes_string)) != 0;
            if (sig_is_ref != actual_is_ref) {
                signature_type_info = actual_type_info;
            }
        }

        if (i > 0) {
            strcat_s(param_types, sizeof(param_types), ", ");
        }
        strcat_s(
            param_types,
            sizeof(param_types),
            emit_il_signature_type_name(signature_type_info, normalized_argument_type_name, sizeof(normalized_argument_type_name)));
    }

    {
        char call_sig[512];
        char return_type_buffer[128] = { 0 };
        const char* signature_return_type = emit_il_signature_type_name(return_type_info, normalized_return_type_name,
            sizeof(normalized_return_type_name));
        strcpy_s(return_type_buffer, sizeof(return_type_buffer), signature_return_type);
        if (emit_il_build_method_call_signature(
                call_sig,
                sizeof(call_sig),
                return_type_buffer,
                EMIT_IL_PAL_NAME,
                expression->operand,
                param_types) != 1) {
            fprintf(stderr, "err: failed to build PAL call signature for %s\n", expression->operand);
            if (pal_function_type_info != NULL) {
                il_typeinfo_destroy(pal_function_type_info);
            }
            return NULL;
        }
        emit_op_call(&g_emit_ctx, call_sig);
    }
    if (pal_function_type_info != NULL) {
        il_typeinfo_destroy(pal_function_type_info);
    }
    return return_type_info;
}

static il_typeinfo* emit_il_try_external_pal_call(
    expression_def* expression,
    il_typeinfo* expected_type_info,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    const char* function_name = expression != NULL ? expression->operand : NULL;
    il_typeinfo* local_symbol = NULL;
    il_typeinfo* int_type_info = emit_il_get_or_register_type(globals, "int32", "int32");
    il_typeinfo* pal_function_type_info = NULL;
    il_typeinfo* pal_return_type_info = NULL;

    if (expression == NULL ||
        function_name == NULL ||
        expression->function_parameters == NULL) {
        return NULL;
    }

    local_symbol = locals != NULL ? il_typeinfo_lookup(locals, (char*)function_name) : NULL;
    if (local_symbol != NULL) {
        return NULL;
    }

    if ((strcmp(function_name, "memmove") == 0 || strcmp(function_name, "memcpy") == 0) &&
        expression->function_parameters != NULL) {
        for (int i = 0; i < expression->function_parameters->length; i++) {
            expression_def* argument_expression = (expression_def*)list_get(expression->function_parameters, i);
            il_typeinfo* argument_type_info = lookup_type_info_by_expression(argument_expression, locals, globals);

            if (argument_type_info != NULL &&
                (argument_type_info->attributes & il_typeinfo_attributes_string) != 0) {
                fprintf(stderr, "err: %s on managed strings is not verifiable in IL; rewrite this to return or track a trimmed slice/index, or use a mutable char[] buffer when the contents must be shifted in place\n",
                    function_name);
                emit_il_pal_call_error = 1;
                return NULL;
            }
        }
    }

    // memset on a managed class is a no-op: CLR zero-initializes objects via newobj.
    if (strcmp(function_name, "memset") == 0 &&
        expression->function_parameters != NULL &&
        expression->function_parameters->length == 3) {
        expression_def* first_arg = (expression_def*)list_get(expression->function_parameters, 0);
        il_typeinfo* first_type = lookup_type_info_by_expression(first_arg, locals, globals);
        if (first_type != NULL && (first_type->attributes & il_typeinfo_attributes_class) != 0) {
            emit_il_comment("memset on managed object is a no-op (CLR zero-inits)");
            emit_op_ldc_i4(&g_emit_ctx, 0);
            return int_type_info;
        }
    }

    // Generic string-destination detection via PAL @string-dest annotations.
    // When first arg is string but PAL only has char[] overloads, rewrite the call.
    if (expression->function_parameters != NULL &&
        expression->function_parameters->length >= 1) {
        expression_def* first_arg = (expression_def*)list_get(expression->function_parameters, 0);
        il_typeinfo* first_arg_type = NULL;

        if (first_arg != NULL && first_arg->operator != NULL &&
            is_member_access_operator(first_arg->operator)) {
            first_arg_type = resolve_member_access_leaf_type(first_arg, locals, globals);
            if (first_arg_type == NULL) {
                first_arg_type = lookup_type_info_by_expression(first_arg, locals, globals);
            }
        }
        else if (first_arg != NULL) {
            first_arg_type = lookup_type_info_by_expression(first_arg, locals, globals);
        }

        if (first_arg_type != NULL &&
            (first_arg_type->attributes & il_typeinfo_attributes_string) != 0) {
            int string_dest_mode = emit_il_lookup_pal_string_dest_mode(function_name);
            if (string_dest_mode == 1 || string_dest_mode == 2) {  // DEFAULT or MODIFY
                il_typeinfo* result = emit_il_string_dest_via_temp(
                    function_name, expression, locals, globals, string_dest_mode);
                if (result != NULL) return result;
            }
            else if (string_dest_mode == 3) {  // FORMAT
                il_typeinfo* result = emit_il_string_dest_format_op(
                    function_name, expression, locals, globals);
                if (result != NULL) return result;
            }
        }
    }

    pal_function_type_info = emit_il_lookup_pal_function_type(function_name, globals);
    pal_return_type_info = emit_il_lookup_pal_return_type(function_name, globals);

    if (pal_function_type_info != NULL &&
        typeinfo_has_managed_varargs(pal_function_type_info) != 0) {
        char param_types[512] = { 0 };
        char normalized_return_type_name[128] = { 0 };
        il_typeinfo* return_type_info = pal_return_type_info != NULL
            ? pal_return_type_info
            : (expected_type_info != NULL ? expected_type_info : int_type_info);

        if (emit_il_setup_for_method_call(
                expression,
                pal_function_type_info,
                locals,
                globals,
                param_types,
                sizeof(param_types),
                0 /*readonly*/) != 1) {
            il_typeinfo_destroy(pal_function_type_info);
            return NULL;
        }

        {
            char call_sig[512];
            char return_type_buffer[128] = { 0 };
            const char* signature_return_type = emit_il_signature_type_name(return_type_info, normalized_return_type_name,
                sizeof(normalized_return_type_name));
            strcpy_s(return_type_buffer, sizeof(return_type_buffer), signature_return_type);
            if (emit_il_build_method_call_signature(
                    call_sig,
                    sizeof(call_sig),
                    return_type_buffer,
                    EMIT_IL_PAL_NAME,
                    function_name,
                    param_types) != 1) {
                fprintf(stderr, "err: failed to build PAL call signature for %s\n", function_name);
                il_typeinfo_destroy(pal_function_type_info);
                return NULL;
            }
            emit_op_call(&g_emit_ctx, call_sig);
        }
        il_typeinfo_destroy(pal_function_type_info);
        return return_type_info;
    }

    if (pal_function_type_info != NULL) {
        il_typeinfo_destroy(pal_function_type_info);
    }

    return emit_il_emit_passthrough_pal_call(
        expression,
        pal_return_type_info != NULL
            ? pal_return_type_info
            : (expected_type_info != NULL ? expected_type_info : int_type_info),
        locals,
        globals);
}

int emit_il_intrinsic(
    expression_def* expression,
    il_typeinfo* expected_type_info,
    il_typeinfo_collection* locals,
    il_typeinfo_collection* globals) {
    expression_def* intrinsic_expression = expression;
    standard_lib_function intrinsic_function = standard_lib_function_none;
    il_typeinfo* function_type_info = NULL;
    char param_types[256] = { 0 };
    char intrinsic_buffer[1024] = { 0 };

    if (expression == NULL) {
        return 0;
    }

    if (intrinsic_expression->kind == expression_kind_cast) {
        intrinsic_expression = intrinsic_expression->right;
    }

    if (intrinsic_expression != NULL &&
        (intrinsic_expression->kind == expression_kind_function ||
         intrinsic_expression->kind == expression_kind_macro) &&
        intrinsic_expression->operand != NULL) {
        intrinsic_function = standard_lib_lookup_function(intrinsic_expression->operand);

        if (intrinsic_function == standard_lib_function_sizeof) {
            expression_def* sizeof_arg = NULL;
            int size_bytes = 0;
            char size_literal[32] = { 0 };

            if (intrinsic_expression->function_parameters == NULL ||
                intrinsic_expression->function_parameters->length != 1) {
                fprintf(stderr, "err: sizeof expects exactly one operand in IL emission\n");
                return -1;
            }

            sizeof_arg = list_get(intrinsic_expression->function_parameters, 0);
            size_bytes = emit_il_sizeof_expression(sizeof_arg, locals, globals);
            if (size_bytes <= 0) {
                fprintf(stderr, "err: sizeof is only supported for known scalar or pointer types in IL\n");
                return -1;
            }

            snprintf(size_literal, sizeof(size_literal), "0x%X", size_bytes);
            if (standard_lib_fill_intrinsic_buffer(
                    standard_lib_function_sizeof,
                    size_literal,
                    intrinsic_buffer,
                    sizeof(intrinsic_buffer)) != 1) {
                fprintf(stderr, "err: failed to emit inline intrinsic body for sizeof\n");
                return -1;
            }

            fprintf(emit_output, "%s", intrinsic_buffer);
            // update shadow stack for sizeof intrinsic (pushes int32)
            emit_il_stack_push_attrs(&shadow_stack, il_typeinfo_attributes_32bits, "int32");
            return 1;
        }if ((intrinsic_function == standard_lib_function_malloc ||
             intrinsic_function == standard_lib_function_realloc) &&
            expected_type_info != NULL &&
            (expected_type_info->attributes & il_typeinfo_attributes_array) != 0 &&
            (expected_type_info->attributes & il_typeinfo_attributes_string) == 0) {
            expression_def* size_expression = NULL;
            expression_def* existing_array_expression = NULL;
            il_typeinfo* size_type_info = il_typeinfo_lookup(globals, "int32");

            if (intrinsic_expression->function_parameters == NULL) {
                fprintf(stderr, "err: %s requires arguments in IL emission\n", intrinsic_expression->operand);
                return -1;
            }

            if (intrinsic_function == standard_lib_function_malloc) {
                if (intrinsic_expression->function_parameters->length != 1) {
                    fprintf(stderr, "err: malloc expects exactly one size argument in IL emission\n");
                    return -1;
                }
                size_expression = list_get(intrinsic_expression->function_parameters, 0);
            }
            else {
                if (intrinsic_expression->function_parameters->length != 2) {
                    fprintf(stderr, "err: realloc expects a source array and size in IL emission\n");
                    return -1;
                }
                existing_array_expression = list_get(intrinsic_expression->function_parameters, 0);
                size_expression = list_get(intrinsic_expression->function_parameters, 1);
            }

            emit_il_comment("evaluate managed allocation size for %s", intrinsic_expression->operand);
            if (emit_il_expression(size_expression, size_type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to evaluate managed allocation size for %s\n", intrinsic_expression->operand);
                return -1;
            }

            if (emit_il_managed_allocation_from_size(expected_type_info, globals) != 1) {
                fprintf(stderr, "err: failed to lower managed allocation for %s\n", intrinsic_expression->operand);
                return -1;
            }

            if (intrinsic_function == standard_lib_function_realloc) {
                emit_il_comment("preserve existing managed array elements during realloc");
                emit_op_stloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);

                if (emit_il_expression(existing_array_expression, expected_type_info, locals, globals, expression_extension_none) == NULL) {
                    fprintf(stderr, "err: failed to evaluate realloc source array\n");
                    return -1;
                }
                emit_op_castclass(&g_emit_ctx, "[mscorlib]System.Array");
                emit_op_ldloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
                emit_op_castclass(&g_emit_ctx, "[mscorlib]System.Array");
                if (emit_il_expression(existing_array_expression, expected_type_info, locals, globals, expression_extension_none) == NULL) {
                    fprintf(stderr, "err: failed to reload realloc source array for length\n");
                    return -1;
                }
                emit_op_ldlen(&g_emit_ctx);
                emit_op_call(&g_emit_ctx, "void [mscorlib]System.Array::Copy(class [mscorlib]System.Array, class [mscorlib]System.Array, int32)");
                emit_op_ldloc(&g_emit_ctx, EMIT_IL_ASSIGNMENT_TEMP_LOCAL);
                emit_op_castclass(&g_emit_ctx, expected_type_info->use_type_name);
            }

            return 1;
        }

        if (intrinsic_function == standard_lib_function_va_start) {
            expression_def* va_list_expression = NULL;
            il_typeinfo* va_list_type_info = NULL;

            if (intrinsic_expression->function_parameters == NULL ||
                intrinsic_expression->function_parameters->length < 1) {
                fprintf(stderr, "err: va_start expects a va_list destination in IL emission\n");
                return -1;
            }

            va_list_expression = list_get(intrinsic_expression->function_parameters, 0);
            va_list_type_info = lookup_type_info_by_expression(va_list_expression, locals, globals);
            if (is_managed_varargs_state_type(va_list_type_info) == 0) {
                fprintf(stderr, "err: va_start requires a managed va_list state local in IL emission\n");
                return -1;
            }

            emit_il_comment("initialize va_list state from the managed varargs parameter");
            {
                char ctor_sig[256];
                snprintf(ctor_sig, sizeof(ctor_sig), "instance void %s::.ctor()", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_newobj(&g_emit_ctx, ctor_sig);
            }
            emit_op_dup(&g_emit_ctx);
            emit_op_ldarg(&g_emit_ctx, EMIT_IL_VARARGS_PARAM_NAME);
            {
                char field_spec[256];
                snprintf(field_spec, sizeof(field_spec), "object[] class %s::values", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_stfld(&g_emit_ctx, field_spec);
            }
            emit_op_dup(&g_emit_ctx);
            emit_op_ldc_i4(&g_emit_ctx, 0);
            {
                char field_spec[256];
                snprintf(field_spec, sizeof(field_spec), "int32 class %s::index", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_stfld(&g_emit_ctx, field_spec);
            }
            if (emit_il_store(va_list_type_info->owner_name, emit_il_load_store_modifier_none, va_list_type_info, NULL) != 1) {
                fprintf(stderr, "err: failed to store initialized va_list state\n");
                return -1;
            }
            return 1;
        }

        if (intrinsic_function == standard_lib_function_va_end) {
            emit_il_comment("va_end is a no-op for managed varargs state");
            return 1;
        }

        if (intrinsic_function == standard_lib_function_va_copy) {
            expression_def* dest_expression = NULL;
            expression_def* source_expression = NULL;
            il_typeinfo* dest_type_info = NULL;
            il_typeinfo* source_type_info = NULL;

            if (intrinsic_expression->function_parameters == NULL ||
                intrinsic_expression->function_parameters->length != 2) {
                fprintf(stderr, "err: va_copy expects destination and source va_list arguments\n");
                return -1;
            }

            dest_expression = list_get(intrinsic_expression->function_parameters, 0);
            source_expression = list_get(intrinsic_expression->function_parameters, 1);
            dest_type_info = lookup_type_info_by_expression(dest_expression, locals, globals);
            source_type_info = lookup_type_info_by_expression(source_expression, locals, globals);
            if (is_managed_varargs_state_type(dest_type_info) == 0 ||
                is_managed_varargs_state_type(source_type_info) == 0) {
                fprintf(stderr, "err: va_copy requires managed va_list values in IL emission\n");
                return -1;
            }

            emit_il_comment("copy managed va_list state");
            {
                char ctor_sig[256];
                snprintf(ctor_sig, sizeof(ctor_sig), "instance void %s::.ctor()", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_newobj(&g_emit_ctx, ctor_sig);
            }
            emit_op_dup(&g_emit_ctx);
            if (emit_il_expression(source_expression, source_type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to load va_copy source values\n");
                return -1;
            }
            {
                char field_spec[256];
                snprintf(field_spec, sizeof(field_spec), "object[] class %s::values", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_ldfld(&g_emit_ctx, field_spec);
                emit_op_stfld(&g_emit_ctx, field_spec);
            }
            emit_op_dup(&g_emit_ctx);
            if (emit_il_expression(source_expression, source_type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to load va_copy source index\n");
                return -1;
            }
            {
                char field_spec[256];
                snprintf(field_spec, sizeof(field_spec), "int32 class %s::index", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_ldfld(&g_emit_ctx, field_spec);
                emit_op_stfld(&g_emit_ctx, field_spec);
            }
            if (emit_il_store(dest_type_info->owner_name, emit_il_load_store_modifier_none, dest_type_info, NULL) != 1) {
                fprintf(stderr, "err: failed to store copied va_list state\n");
                return -1;
            }
            return 1;
        }

        if (intrinsic_function == standard_lib_function_va_arg) {
            expression_def* va_list_expression = NULL;
            expression_def* requested_type_expression = NULL;
            il_typeinfo* va_list_type_info = NULL;
            il_typeinfo* requested_type_info = expected_type_info;
            int owns_requested_type_info = 0;
            int use_promoted_numeric_unbox = 0;

            if (intrinsic_expression->function_parameters == NULL ||
                intrinsic_expression->function_parameters->length != 2) {
                fprintf(stderr, "err: va_arg expects a va_list and requested type in IL emission\n");
                return -1;
            }

            va_list_expression = list_get(intrinsic_expression->function_parameters, 0);
            requested_type_expression = list_get(intrinsic_expression->function_parameters, 1);
            va_list_type_info = lookup_type_info_by_expression(va_list_expression, locals, globals);
            if (is_managed_varargs_state_type(va_list_type_info) == 0) {
                fprintf(stderr, "err: va_arg requires a managed va_list state local in IL emission\n");
                return -1;
            }

            if (requested_type_expression != NULL &&
                requested_type_expression->operand != NULL &&
                requested_type_expression->operand[0] != '\0') {
                char requested_type_name[128] = { 0 };
                strcpy_s(requested_type_name, sizeof(requested_type_name), requested_type_expression->operand);
                for (int i = 0; i < requested_type_expression->dereference_count; i++) {
                    strcat_s(requested_type_name, sizeof(requested_type_name), "*");
                }
                requested_type_info = il_typeinfo_lookup(globals, requested_type_name);
                if (requested_type_info == NULL) {
                    requested_type_info = il_typeinfo_parse_il_typeinfo(NULL, requested_type_name);
                    owns_requested_type_info = requested_type_info != NULL ? 1 : 0;
                }
            }

            if (requested_type_info == NULL) {
                fprintf(stderr, "err: failed to resolve va_arg requested type in IL emission\n");
                return -1;
            }

            if ((requested_type_info->attributes & il_typeinfo_attributes_native_int) != 0 &&
                is_managed_reference_type(requested_type_info) == 0) {
                fprintf(stderr, "err: pointer va_arg access is not yet supported in IL emission\n");
                if (owns_requested_type_info != 0) {
                    il_typeinfo_destroy(requested_type_info);
                }
                return -1;
            }

            emit_il_comment("load the next value from the managed va_list state");
            if (emit_il_expression(va_list_expression, va_list_type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to load va_arg state values\n");
                if (owns_requested_type_info != 0) {
                    il_typeinfo_destroy(requested_type_info);
                }
                return -1;
            }
            {
                char values_spec[256];
                snprintf(values_spec, sizeof(values_spec), "object[] class %s::values", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_ldfld(&g_emit_ctx, values_spec);
            }
            if (emit_il_expression(va_list_expression, va_list_type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to load va_arg index value\n");
                if (owns_requested_type_info != 0) {
                    il_typeinfo_destroy(requested_type_info);
                }
                return -1;
            }
            {
                char index_spec[256];
                snprintf(index_spec, sizeof(index_spec), "int32 class %s::index", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_ldfld(&g_emit_ctx, index_spec);
            }
            if (emit_il_expression(va_list_expression, va_list_type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to reload va_arg state for index update\n");
                if (owns_requested_type_info != 0) {
                    il_typeinfo_destroy(requested_type_info);
                }
                return -1;
            }
            emit_op_dup(&g_emit_ctx);
            {
                char index_spec[256];
                snprintf(index_spec, sizeof(index_spec), "int32 class %s::index", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_ldfld(&g_emit_ctx, index_spec);
            }
            emit_op_ldc_i4(&g_emit_ctx, 1);
            emit_op_add(&g_emit_ctx);
            {
                char index_spec[256];
                snprintf(index_spec, sizeof(index_spec), "int32 class %s::index", EMIT_IL_VARARGS_STATE_NAME);
                emit_op_stfld(&g_emit_ctx, index_spec);
            }
            emit_op_ldelem_ref(&g_emit_ctx);

            use_promoted_numeric_unbox =
                (requested_type_info->attributes & (il_typeinfo_attributes_char |
                                                    il_typeinfo_attributes_8bits |
                                                    il_typeinfo_attributes_16bits)) != 0 ||
                ((requested_type_info->attributes & il_typeinfo_attributes_real) != 0 &&
                 (requested_type_info->attributes & il_typeinfo_attributes_64bits) == 0);

            if (is_managed_reference_type(requested_type_info) != 0) {
                if ((requested_type_info->attributes & il_typeinfo_attributes_string) != 0) {
                    emit_op_castclass(&g_emit_ctx, "[mscorlib]System.String");
                }
                else {
                    emit_op_castclass(&g_emit_ctx, requested_type_info->use_type_name);
                }
            }
            else if (use_promoted_numeric_unbox != 0) {
                if ((requested_type_info->attributes & il_typeinfo_attributes_real) != 0) {
                    emit_op_unbox_any(&g_emit_ctx, "float64");
                }
                else {
                    emit_op_unbox_any(&g_emit_ctx, "int32");
                }
                if (emit_il_conversion(requested_type_info->attributes) != 1) {
                    fprintf(stderr, "err: failed to convert unboxed va_arg value\n");
                    if (owns_requested_type_info != 0) {
                        il_typeinfo_destroy(requested_type_info);
                    }
                    return -1;
                }
            }
            else {
                emit_op_unbox_any(&g_emit_ctx, requested_type_info->use_type_name);
            }

            if (owns_requested_type_info != 0) {
                il_typeinfo_destroy(requested_type_info);
            }

            return 1;
        }

        if (intrinsic_function == standard_lib_function_free) {
            expression_def* free_arg = NULL;
            il_typeinfo* free_arg_type_info = NULL;

            if (intrinsic_expression->function_parameters == NULL ||
                intrinsic_expression->function_parameters->length != 1) {
                fprintf(stderr, "err: free expects exactly one argument in IL emission\n");
                return -1;
            }

            free_arg = list_get(intrinsic_expression->function_parameters, 0);
            if (free_arg == NULL) {
                fprintf(stderr, "err: missing free argument for IL emission\n");
                return -1;
            }

            free_arg_type_info = lookup_type_info_by_expression(free_arg, locals, globals);
            if (free_arg_type_info == NULL) {
                free_arg_type_info = expected_type_info != NULL ? expected_type_info : il_typeinfo_lookup(globals, "native int");
            }

            emit_il_comment("evaluate argument 0 for free");
            if (emit_il_expression(
                    free_arg,
                    free_arg_type_info,
                    locals,
                    globals,
                    expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to evaluate intrinsic argument for free\n");
                return -1;
            }

            if (standard_lib_fill_intrinsic_buffer(
                    intrinsic_function,
                    NULL,
                    intrinsic_buffer,
                    sizeof(intrinsic_buffer)) != 1) {
                fprintf(stderr, "err: failed to emit intrinsic body for free\n");
                return -1;
            }

            fprintf(emit_output, "%s", intrinsic_buffer);
            // update shadow stack for free intrinsic (pop the freed pointer)
            emit_il_stack_pop(&shadow_stack, "free.arg");
            return 1;
        }

        if (intrinsic_function == standard_lib_function_malloc) {
            int setup_ok = 0;
            function_type_info = il_typeinfo_lookup(globals, intrinsic_expression->operand);
            if (function_type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for intrinsic %s\n", intrinsic_expression->operand);
                return -1;
            }

            if (emit_il_setup_for_method_call(
                          intrinsic_expression,
                          function_type_info,
                          locals,
                          globals,
                          param_types,
                          sizeof(param_types),
                          0 /*readonly*/) == 1) {
                setup_ok = 1;
            }

            if (setup_ok != 1) {
                fprintf(stderr, "err: failed to setup inline intrinsic call for %s\n", intrinsic_expression->operand);
                return -1;
            }

            if (intrinsic_function == standard_lib_function_malloc &&
                emit_il_is_valid_malloc_target(expected_type_info) == 0) {
                fprintf(stderr, "err: malloc requires a typed cast or assignment target with managed type info for verifiable inline IL\n");
                return -1;
            }

            // string targets: malloc(n) for char* is a managed string alloc;
            // emit pop + ldstr "" since strings are immutable and the
            // subsequent strcpy/assignment provides the real value
            if (intrinsic_function == standard_lib_function_malloc &&
                (expected_type_info->attributes & il_typeinfo_attributes_string) != 0) {
                emit_op_pop(&g_emit_ctx);
                emit_op_ldstr(&g_emit_ctx, "");
                return 1;
            }

            if (standard_lib_fill_intrinsic_buffer(
                    intrinsic_function,
                    intrinsic_function == standard_lib_function_malloc ? expected_type_info->use_type_name : NULL,
                    intrinsic_buffer,
                    sizeof(intrinsic_buffer)) != 1) {
                fprintf(stderr, "err: failed to emit inline intrinsic body for %s\n", intrinsic_expression->operand);
                return -1;
            }

            fprintf(emit_output, "%s", intrinsic_buffer);

            // update shadow stack for malloc intrinsic (pop size, push object)
            if (intrinsic_function == standard_lib_function_malloc) {
                emit_il_stack_pop(&shadow_stack, "malloc.size");
                emit_il_stack_push_attrs(&shadow_stack, il_typeinfo_attributes_class, expected_type_info->use_type_name);
            }

            return 1;
        }
    }

    if (expression->kind == expression_kind_array_initialization) {
        if (expected_type_info != NULL &&
            (expected_type_info->attributes & il_typeinfo_attributes_array) == 0) {
            return 0;
        }

        // check if this is a variant of int a[] = {0} or a[] = {0,0,0,0,0};
        if (expression->array_details != NULL && expression->array_details->length > 0) {
            // check if all 0's
            int zeros = 0;
            for (int i = 0; i < expression->array_details->length; i++) {
                expression_def* size = list_get(expression->array_details, i);
                if (size->kind == expression_kind_constant_number && 
                    size->left == NULL && size->right == NULL &&
                    strcmp(size->operand, "0") == 0) {
                    zeros++;
                }
            }
            if (zeros == expression->array_details->length) {
                // all arrays are zero init so no work necessary
                return 1;
            }
        }
    }

    return 0;
}

int is_assignment(
    char* operator) {
    if (operator == NULL) return 0;
    // check for assignment operators
    if (strcmp(operator, "=") == 0 ||
        strcmp(operator, "+=") == 0 ||
        strcmp(operator, "-=") == 0 ||
        strcmp(operator, "*=") == 0 ||
        strcmp(operator, "/=") == 0 ||
        strcmp(operator, "%=") == 0 ||
        strcmp(operator, "&=") == 0 ||
        strcmp(operator, "|=") == 0 ||
        strcmp(operator, "^=") == 0 ||
        strcmp(operator, "<<=") == 0 ||
        strcmp(operator, ">>=") == 0) {
        return 1;
    }
    return 0;
}

static int assignment_preserves_value(expression_def* expression) {
    if (expression == NULL || expression->operator == NULL || is_assignment(expression->operator) == 0) {
        return 0;
    }
    return 1;
}

static int expression_leaves_value(expression_def* expression) {
    if (expression == NULL) {
        return 0;
    }

    if (expression->operator != NULL) {
        if (is_assignment(expression->operator)) {
            return assignment_preserves_value(expression);
        }

        if (strcmp(expression->operator, ",") == 0) {
            return expression_leaves_value(expression->right);
        }
    }

    return 1;
}

static int expression_statement_needs_pop(expression_def* expression, il_typeinfo* type_info) {
    if (expression == NULL || type_info == NULL) {
        return 0;
    }

    if ((type_info->attributes & il_typeinfo_attributes_void) != 0 ||
        strcmp(type_info->use_type_name, "void") == 0) {
        return 0;
    }

    if (expression_leaves_value(expression) == 0) {
        return 0;
    }

    return 1;
}

int emit_il_variable_definition(
    variable_def* variable, 
    il_typeinfo* type_info) {
    if (variable == NULL) return 0;
    if (type_info == NULL) {
        fprintf(stderr, "err: type info is NULL or empty\n");
        return 0;
    }
    if (variable->name == NULL || strlen(variable->name) == 0) {
        fprintf(emit_output, "// variable name is NULL or empty\n");
        return 1;
    }

    // validation on things that are not supported
    //  1. bit fields are not supported
    if (variable->assignment_operator != NULL && strcmp(variable->assignment_operator,":") == 0) {
        fprintf(emit_output, "// bit field %s is not supported in IL\n", variable->name);
        return 1;
    }
    else if (variable->assignment_operator != NULL && strcmp(variable->assignment_operator, "=") != 0) {
        // only assignment operator is supported
        fprintf(emit_output, "// assignment operator %s is not supported in IL\n", variable->assignment_operator);
        return 1;
    }

    if (type_info->kind == il_typeinfo_kind_global &&
        global_field_has_been_emitted(variable->name)) {
        fprintf(emit_output, "// duplicate global declaration %s is already emitted\n", variable->name);
        return 1;
    }

    // name and type
    switch(variable->kind) {
    case variable_kind_variable:
    case variable_kind_array_variable:
        // variable
        if (type_info->is_il_keyword) {
            fprintf(emit_output, "  .field public %s '%s'", type_info->def_type_name, variable->name);
        }
        else {
            fprintf(emit_output, "  .field public %s %s", type_info->def_type_name, variable->name);
        }
        if (type_info->kind == il_typeinfo_kind_global) {
            remember_emitted_global_field(variable->name);
        }
        break;

    case variable_kind_define:
        // this is a define, not a variable
        fprintf(emit_output, "// define %s is not supported\n", variable->name);
        return 1;

    case variable_kind_varargs:
        // this is a varargs, not a variable
        fprintf(emit_output, "// varargs %s is not supported\n", variable->name);
        return 1;

    default:
        fprintf(stderr, "err: unknown variable kind %d\n", variable->kind);
        return 0;
    }

    // if enum or static variable, emit initialization
    if (type_info->attributes & il_typeinfo_attributes_static || 
        type_info->attributes & il_typeinfo_attributes_enum) {
        // assignment and initialization
        if (variable->initialization_expression != NULL) {
            // only emit numeric values
            if (variable->initialization_expression->kind == expression_kind_constant_number) {
                if (strstr(variable->initialization_expression->operand, ".") != NULL) {
                    // real
                    // check if there is a type info within the real
                    char real[64] = {0};
                    strcpy_s(real, sizeof(real), variable->initialization_expression->operand);
                    if (real[strlen(real) - 1] == 'f' || real[strlen(real) - 1] == 'F') {
                        // remove the f/F at the end
                        real[strlen(real) - 1] = '\0';
                    }
                    if (type_info->attributes & il_typeinfo_attributes_enum) {
                        fprintf(emit_output, " %s float32(%s)", 
                            variable->assignment_operator, 
                            real);
                    }
                    else {
                        fprintf(emit_output, " %s %s(%s)", 
                            variable->assignment_operator, 
                            type_info->use_type_name, 
                            real);
                    }
                }
                else {
                    long long hex_value = string_to_numeric(variable->initialization_expression->operand);
                    // numeric
                    if (type_info->attributes & il_typeinfo_attributes_enum) {
                        fprintf(emit_output, " %s int32(0x%llX)", 
                            variable->assignment_operator, 
                            hex_value);
                    }
                    else {
                        fprintf(emit_output, " %s %s(0x%llX)", 
                            variable->assignment_operator, 
                            type_info->use_type_name, 
                            hex_value);
                    }
                }

                // indicate that the initialization is emitted
                type_info->is_initialization_emitted = 1;
            }
            else if (variable->initialization_expression->kind == expression_kind_constant_string) {
                char escaped_string[1024] = {0};
                // emit string initialization
                escape_emit_il_string_literal(variable->initialization_expression->operand, escaped_string, sizeof(escaped_string));
                fprintf(emit_output, " %s \"%s\"", variable->assignment_operator, escaped_string);

                // indicate that the initialization is emitted
                type_info->is_initialization_emitted = 1;
            }
            else if (variable->initialization_expression->kind == expression_kind_constant_character) {
                // emit character initialization (handles escape sequences, hex, unicode)
                unsigned int char_value = char_to_numeric(variable->initialization_expression->operand);
                fprintf(emit_output, " %s int32(0x%X)", variable->assignment_operator, char_value);

                // indicate that the initialization is emitted
                type_info->is_initialization_emitted = 1;
            }
            else {
                fprintf(emit_output, " // initialization expression is not supported in IL");
            }
        }
    }

    fprintf(emit_output, "\n");

    return 1;
}

int emit_il_type(
    type_def* type, 
    il_typeinfo* type_info, 
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals) {
    // emit the type in il syntax
    // eg. 
    // .class public sequential ansi sealed beforefieldinit MyStruct extends [mscorlib]System.ValueType
    //{
    //  .field public int32 I
    //  .field public float32 F
    //} // end of class MyStruct
    if (type == NULL) return 0;
    if (type_info == NULL || strlen(type_info->def_type_name) == 0) {
        fprintf(stderr, "err: type name is NULL or empty\n");
        return 0;
    }

    // definition
    if (type->kind & type_kind_union) {
        // Managed IL does not model C union field overlap directly, but emitting a carrier
        // type keeps references to the union verifiable and lets unsupported methods fall back cleanly.
        fprintf(emit_output, ".class public ansi beforefieldinit %s extends [mscorlib]System.Object {\n", type_info->owner_name);
    }
    else if (type_info->attributes & il_typeinfo_attributes_class) {
        fprintf(emit_output, ".class public ansi beforefieldinit %s extends [mscorlib]System.Object {\n", type_info->owner_name);
    }
    else if (type_info->attributes & il_typeinfo_attributes_enum) {
        fprintf(emit_output, ".class public auto ansi sealed %s extends [mscorlib]System.Enum {\n", type_info->owner_name);
        fprintf(emit_output, "  .field public specialname rtspecialname int32 value__\n");
    }
    else {
        fprintf(stderr, "err: unknown type attributes %d for type %s\n", type_info->attributes, type_info->def_type_name);
        return 0;
    }

    // emit the members
    variable_collection* members = type->members;
    int max_array_dimension = 0;
    long long next_enum_value = 0;
    while (members != NULL) {
        if (members->variable == NULL) {
            fprintf(stderr, "err: member variable is NULL\n");
            return 0;
        }

        // ensure the variable has a name
        if (members->variable->name != NULL) {
            // get the type info for this variable
            il_typeinfo* member_type_info = il_typeinfo_lookup_child(type_info, members->variable->name);
            if (member_type_info == NULL) {
                fprintf(stderr, "err: failed to parse type info for member %s\n", members->variable->name);
                return 0;
            }

            // emit the field
            if (type_info->attributes & il_typeinfo_attributes_enum) {
                long long enum_value = next_enum_value;

                if (members->variable->initialization_expression != NULL) {
                    if (is_constant_expression(members->variable->initialization_expression) != 0) {
                        enum_value = evaluate_constant_expression(members->variable->initialization_expression);
                    }
                }

                if (member_type_info->is_il_keyword) {
                    if (enum_value < 0) {
                        fprintf(emit_output, "  .field public static literal int32 '%s' = int32(%lld)\n", members->variable->name, enum_value);
                    }
                    else {
                        fprintf(emit_output, "  .field public static literal int32 '%s' = int32(0x%llX)\n", members->variable->name, enum_value);
                    }
                }
                else {
                    if (enum_value < 0) {
                        fprintf(emit_output, "  .field public static literal int32 %s = int32(%lld)\n", members->variable->name, enum_value);
                    }
                    else {
                        fprintf(emit_output, "  .field public static literal int32 %s = int32(0x%llX)\n", members->variable->name, enum_value);
                    }
                }

                next_enum_value = enum_value + 1;

                // Register enum value for later lookup by name
                if (enum_value_count < 4096) {
                    strcpy_s(enum_value_names[enum_value_count], 128, members->variable->name);
                    enum_value_values[enum_value_count] = (int)enum_value;
                    enum_value_count++;
                }
            }
            else if (member_type_info->attributes & il_typeinfo_attributes_const) {
                if (member_type_info->is_il_keyword) {
                    fprintf(emit_output, "  .field public initonly %s", member_type_info->use_type_name);
                }
                else {
                    fprintf(emit_output, "  .field public initonly %s", member_type_info->use_type_name);
                }
                if (member_type_info->attributes & il_typeinfo_attributes_volatile) {
                    fprintf(emit_output, " modreq([mscorlib]System.Runtime.CompilerServices.IsVolatile)");
                }
                if (member_type_info->is_il_keyword) {
                    fprintf(emit_output, " '%s'\n", members->variable->name);
                }
                else {
                    fprintf(emit_output, " %s\n", members->variable->name);
                }
            }
            else if (member_type_info->attributes & il_typeinfo_attributes_union) {
                fprintf(emit_output, "// %s %s not supported \n", members->variable->type_name, members->variable->name);
            }
            else if (emit_il_variable_definition(members->variable, member_type_info) != 1) {
                fprintf(stderr, "err: failed to emit variable %s\n", members->variable->name);
                il_typeinfo_destroy(member_type_info);
                return 0;
            }

            // make note of array initializations
            if (member_type_info->attributes & il_typeinfo_attributes_array) {
                if (members->variable->array_sizes->length > max_array_dimension) {
                    max_array_dimension = members->variable->array_sizes->length;
                }
            }
        }

        // advance
        members = members->next;
    }
    fprintf(emit_output, "\n");

    // note: emit initialization for structs (which is in the ctor)
    //  not needed, as C structs cannot have initialization (except for array members)

    if ((type->kind & type_kind_union) || (type_info->attributes & il_typeinfo_attributes_class)) {
        // emit the constructor
        if (emit_il_method_header("void", ".ctor", "") != 1) {
            fprintf(stderr, "err: failed to emit constructor for type %s\n", type_info->def_type_name);
            return 0;
        }
        emit_il_comment("initialize instance fields for %s", type_info->owner_name);

        // add locals for the loop variables to initialize the arrays
        // one per dimension
        if (max_array_dimension > 0) {
            emit_il_comment("reserve loop locals for nested array field initialization");
            fprintf(emit_output, "    .locals init (");
            for (int i = 0; i < max_array_dimension; i++) {
                if (i != 0) fprintf(emit_output, ", ");
                fprintf(emit_output, "int32 V_%d", i);
            }
            fprintf(emit_output, ")\n");
        }

        // call the base constructor
        emit_il_comment("run the base System.Object constructor");
        emit_op_ldarg(&g_emit_ctx, "0");
        emit_op_call(&g_emit_ctx, "instance void [mscorlib]System.Object::.ctor()");

        // enumerate array types and initialize
        members = type->members;
        char class_name[128] = {0};
        strcpy_s(class_name, sizeof(class_name), type_info->use_type_name);
        strcat_s(class_name, sizeof(class_name), "::");
        while (members != NULL) {
            if (members->variable == NULL) {
                fprintf(stderr, "err: member variable is NULL\n");
                return 0;
            }

            // get the type info for this variable
            il_typeinfo* member_type_info = il_typeinfo_lookup_child(type_info, members->variable->name);
            if (member_type_info == NULL) {
                fprintf(stderr, "err: failed to parse type info for member %s\n", members->variable->name);
                return 0;
            }

            // emit array initialization
            if (member_type_info->attributes & il_typeinfo_attributes_array) {
                if (emit_il_array_has_explicit_or_inferable_size(members->variable) == 0) {
                    emit_il_comment("leave array field %s uninitialized because its bound is incomplete", members->variable->name);
                }
                else {
                    emit_il_comment("initialize array field %s", members->variable->name);
                    if (emit_il_array_initialize(members->variable, member_type_info, class_name, array_init_location_instance_field, locals, globals) != 1) {
                        fprintf(stderr, "err: failed to emit array initialization for field %s\n", members->variable->name);
                        return 0;
                    }
                }
            }

            // advance
            members = members->next;
        }

        // end of constructor
        if (emit_il_method_footer(".ctor", 1) != 1) {
            fprintf(stderr, "err: failed to emit constructor footer for type %s\n", type_info->def_type_name);
            return 0;
        }
    }

    // end of class
    fprintf(emit_output, "} // end of class %s\n", type_info->owner_name);
    fprintf(emit_output, "\n");

    return 1;
}

int emit_il_setup_for_method_call(
    expression_def* expression, 
    il_typeinfo* type_info, 
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals, 
    char* param_types, 
    int length, 
    int readonly) {
    if (expression == NULL || type_info == NULL || param_types == NULL || length <= 0) {
        fprintf(stderr, "err: expression, type_info, param_types or length is NULL or invalid\n");
        return 0;
    }

    
    // setup the arguments for the method call
    if (type_info->children != NULL && (readonly == 1 || expression->function_parameters != NULL)) {
        int has_managed_varargs = typeinfo_has_managed_varargs(type_info);
        int fixed_param_count = type_info->children->length - (has_managed_varargs ? 1 : 0);
        int actual_param_count = expression->function_parameters != NULL ? expression->function_parameters->length : 0;

        if (expression->operand != NULL) {
            emit_il_comment("prepare arguments for call to %s", expression->operand);
        }

        if (readonly == 0 &&
            ((has_managed_varargs == 0 && fixed_param_count != actual_param_count) ||
             (has_managed_varargs != 0 && actual_param_count < fixed_param_count))) {
            fprintf(stderr, "err: function %s has %d parameters, but type info expects %d fixed parameters%s\n",
                expression->operand,
                actual_param_count,
                fixed_param_count,
                has_managed_varargs != 0 ? " plus managed varargs" : "");
            return 0;
        }

        // emit the fixed parameters
        for(int i = 0; i < fixed_param_count; i++) {
            // get the type information
            il_typeinfo* param_type_info = (il_typeinfo*)list_get(type_info->children, i);

            // emit the setup (do not if readonly)
            if (readonly == 0) {
                expression_def* function_param_exp = (expression_def*)list_get(expression->function_parameters, i);
                il_typeinfo* argument_type_info = NULL;
                emit_il_comment("evaluate argument %d for %s", i, expression->operand);

                expression_extensions param_extra = expression_extension_none;
                if (param_type_info->attributes & il_typeinfo_attributes_byref) {
                    param_extra |= expression_extension_byref_address;
                }

                argument_type_info = emit_il_expression(function_param_exp, param_type_info, locals, globals, param_extra);
                if (argument_type_info == NULL) {
                    fprintf(emit_output, "// failed to emit parameter %d\n", i);
                    return 0;
                }

                if ((param_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
                    (argument_type_info->attributes & il_typeinfo_attributes_array) != 0 &&
                    (argument_type_info->attributes & il_typeinfo_attributes_char) != 0) {
                    emit_il_comment("convert the char[] argument into a managed string for parameter %d", i);
                    {
                        char call_sig[256];
                        snprintf(call_sig, sizeof(call_sig), "string %s::char_buffer_to_string(char[])", EMIT_IL_PAL_NAME);
                        emit_op_call(&g_emit_ctx, call_sig);
                    }
                    argument_type_info = param_type_info;
                }
                else if ((param_type_info->attributes & il_typeinfo_attributes_array) != 0 &&
                         (param_type_info->attributes & il_typeinfo_attributes_char) != 0 &&
                         (argument_type_info->attributes & il_typeinfo_attributes_string) != 0) {
                    emit_il_comment("convert the string argument into a char[] for parameter %d", i);
                    emit_op_call(&g_emit_ctx, "char[] PALIL::string_to_char_buffer(string)");
                    argument_type_info = param_type_info;
                }

                // Only apply numeric width conversion when both the parameter and the
                // argument are actually numeric types.  A reference type (string, class)
                // on the stack must never be conv'd to a numeric width.
                if (emit_il_coerce_arg(param_type_info, argument_type_info) != 1) {
                    fprintf(stderr, "err: failed to convert parameter %d for %s\n", i, expression->operand);
                    return 0;
                }
            }

            // build a param list
            if (strlen(param_types) > 0) strcat_s(param_types, length, ", ");
            strcat_s(param_types, length, param_type_info->use_type_name);
            if (param_type_info->attributes & il_typeinfo_attributes_byref) {
                strcat_s(param_types, length, "&");
            }
        }

        if (has_managed_varargs != 0) {
            int trailing_arg_count = actual_param_count - fixed_param_count;

            if (readonly == 0) {
                emit_il_comment("pack %d trailing argument%s into the managed varargs array",
                    trailing_arg_count,
                    trailing_arg_count == 1 ? "" : "s");
                emit_op_ldc_i4(&g_emit_ctx, trailing_arg_count);
                emit_op_newarr(&g_emit_ctx, "object");

                for (int i = 0; i < trailing_arg_count; i++) {
                    expression_def* function_param_exp = (expression_def*)list_get(expression->function_parameters, fixed_param_count + i);
                    il_typeinfo* argument_type_info = lookup_type_info_by_expression(function_param_exp, locals, globals);
                    il_typeinfo* temporary_argument_type_info = NULL;

                    emit_il_comment("capture variadic argument %d for %s", fixed_param_count + i, expression->operand);
                    emit_op_dup(&g_emit_ctx);
                    emit_op_ldc_i4(&g_emit_ctx, i);

                    if (argument_type_info == NULL) {
                        argument_type_info = infer_managed_varargs_argument_type(function_param_exp, globals);
                    }

                    if (argument_type_info == NULL) {
                        temporary_argument_type_info = il_typeinfo_parse_il_typeinfo(NULL, "int32");
                        argument_type_info = temporary_argument_type_info;
                    }

                    argument_type_info = emit_il_expression(function_param_exp, argument_type_info, locals, globals, expression_extension_none);
                    if (argument_type_info == NULL) {
                        if (temporary_argument_type_info != NULL) {
                            il_typeinfo_destroy(temporary_argument_type_info);
                        }
                        fprintf(stderr, "err: failed to emit variadic argument %d for %s\n", fixed_param_count + i, expression->operand);
                        return 0;
                    }

                    if (emit_il_box_argument_for_varargs(argument_type_info) != 1) {
                        if (temporary_argument_type_info != NULL) {
                            il_typeinfo_destroy(temporary_argument_type_info);
                        }
                        fprintf(stderr, "err: failed to box variadic argument %d for %s\n", fixed_param_count + i, expression->operand);
                        return 0;
                    }

                    if (temporary_argument_type_info != NULL) {
                        il_typeinfo_destroy(temporary_argument_type_info);
                    }
                    emit_op_stelem_ref(&g_emit_ctx);
                }
            }

            if (strlen(param_types) > 0) strcat_s(param_types, length, ", ");
            strcat_s(param_types, length, "object[]");
        }
    }

    return 1;
}

int emit_il_native_int_size_mul(
    expression_def* expression, 
    il_typeinfo* operand_type_info, 
    il_typeinfo* type_info) {
    // check that the virtaul stack has whole numeric type
    if (type_info->attributes & il_typeinfo_attributes_real || type_info->attributes & il_typeinfo_attributes_class) {
        fprintf(stderr, "err: invalid non-numeric type on the stack\n");
        return 0;
    }

    // multiply the value on the stack by the size of the underlying type
    int multiplier = 1;
    if (type_info->attributes & il_typeinfo_attributes_8bits) multiplier = 1;
    else if (type_info->attributes & il_typeinfo_attributes_16bits) multiplier = 2;
    else if (type_info->attributes & il_typeinfo_attributes_32bits) multiplier = 4;
    else if (type_info->attributes & il_typeinfo_attributes_64bits) multiplier = 8;
    else {
        fprintf(stderr, "err: invalid type on the stack\n");
        return 0;
    }

    // emit the scaling factor
    emit_il_comment(
        "scale pointer offset for %s by %d-byte element size",
        (expression != NULL && expression->operand != NULL) ? expression->operand : "<expr>",
        multiplier);
    emit_op_ldc_i4(&g_emit_ctx, multiplier);
    emit_op_mul(&g_emit_ctx);

    // emit the conversion
    emit_il_conversion(il_typeinfo_attributes_native_int);

    return 1;
}


// Returns updated type_info, or NULL on error.

// Sets emit_il_var_result to updated type_info (or NULL on error).
// Sets emit_il_var_* statics for the caller to read back.
static void emit_il_expr_variable(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals,
        expression_extensions extra,
        const char* class_name) {

    il_typeinfo* operand_type_info = NULL;
    expression_def* array_index = NULL;
    char param_types[256] = {0};
    int local_is_simple_assignment = 0;
    int local_is_assignment = 0;
    int local_continue_member_chain = 0;
    int local_early_return = 0;
    il_typeinfo* local_implicit_target_type = NULL;
    char local_implicit_class_name[128] = {0};
    char local_implicit_target_name[128] = {0};
    char local_class_name[128] = {0};
    strcpy_s(local_class_name, sizeof(local_class_name), class_name);

    // check if constant (NULL)
    if (strcmp(expression->operand, "NULL") == 0) {
        if (type_info->attributes & (il_typeinfo_attributes_class |
                                     il_typeinfo_attributes_string |
                                     il_typeinfo_attributes_delegate |
                                     il_typeinfo_attributes_array)) {
            emit_op_ldnull(&g_emit_ctx);
        }
        else {
            emit_op_ldc_i4(&g_emit_ctx, 0);
            emit_il_conversion(type_info->attributes);
        }
    }
    else if (strcmp(expression->operand, "INT_MAX") == 0) {
        emit_op_ldc_i4(&g_emit_ctx, 0x7FFFFFFF);
    }
    else if (strcmp(expression->operand, "INT_MIN") == 0) {
        emit_op_ldc_i4_raw(&g_emit_ctx, "0x80000000");
    }
    else {
        // lookup type information 
        if (type_info->attributes & il_typeinfo_attributes_class) {
            // this may be a variable and need to unwrap the type
            if (type_info->children == NULL) {
                operand_type_info = il_typeinfo_lookup(globals, type_info->use_type_name);

                if (operand_type_info != NULL) {
                    // set this as the typeinfo
                    type_info = operand_type_info;
                }
            }

            // check if class field
            operand_type_info = il_typeinfo_lookup_child(type_info, expression->operand);

            // Scope-shadowing guard: when we are NOT inside a member-access
            // chain (no expression_extension_member_access flag), a local or
            // parameter takes priority over an identically-named field.
            // E.g. parameter `function` of type function_def_struct should
            // resolve as the variable, not as field basic_block_struct::function.
            // Inside a member chain the field resolution is correct.
            if (operand_type_info != NULL && (extra & expression_extension_member_access) == 0) {
                il_typeinfo* scope_var = il_typeinfo_lookup(locals, expression->operand);
                if (scope_var != NULL) {
                    operand_type_info = NULL;
                }
            }

            // add the class name
            if (operand_type_info != NULL) {
                // add the class name to the type
                sprintf_s(local_class_name, sizeof(local_class_name), "%s::", type_info->use_type_name);
            }
        }

        // lookup type information - locals first so scope shadowing wins
        if (operand_type_info == NULL) {
            operand_type_info = il_typeinfo_lookup(locals, expression->operand);
            if (operand_type_info == NULL) {
                operand_type_info = il_typeinfo_lookup(globals, expression->operand);
                if (operand_type_info != NULL) {
                    if (operand_type_info->def_type_name[0] != '\0' &&
                        strcmp(operand_type_info->def_type_name, "PALIL") == 0) {
                        strcpy_s(local_class_name, sizeof(local_class_name), "PALIL::");
                    }
                    else {
                        strcpy_s(local_class_name, sizeof(local_class_name), "Global::");
                    }
                }
            }
            // fallback: check PAL static fields
            if (operand_type_info == NULL) {
                operand_type_info = emit_il_lookup_pal_static_field(expression->operand, globals);
                if (operand_type_info != NULL) {
                    strcpy_s(local_class_name, sizeof(local_class_name), "PALIL::");
                }
            }
            // fallback: check enum literal values — emit as constant
            if (operand_type_info == NULL) {
                int enum_ordinal = emit_il_lookup_enum_ordinal(expression->operand, globals);
                if (enum_ordinal >= 0) {
                    emit_il_comment("load enum constant %s", expression->operand);
                    emit_op_ldc_i4(&g_emit_ctx, enum_ordinal);
                    type_info = il_typeinfo_lookup(globals, "int32");
                    if (type_info == NULL) {
                        type_info = il_typeinfo_parse_il_typeinfo(NULL, "int32");
                        if (type_info != NULL) il_typeinfo_collection_add(globals, type_info);
                    }
                    emit_il_var_is_simple_assignment = local_is_simple_assignment;
                    emit_il_var_is_assignment = local_is_assignment;
                    emit_il_var_continue_member_chain = local_continue_member_chain;
                    emit_il_var_early_return = 0;
                    emit_il_var_implicit_target_type = local_implicit_target_type;
                    strcpy_s(emit_il_var_implicit_class_name, sizeof(emit_il_var_implicit_class_name), local_implicit_class_name);
                    strcpy_s(emit_il_var_implicit_target_name, sizeof(emit_il_var_implicit_target_name), local_implicit_target_name);
                    strcpy_s(emit_il_var_class_name, sizeof(emit_il_var_class_name), local_class_name);
                    emit_il_var_result = type_info; return;
                }
            }
        }

        if (operand_type_info == NULL) {
            fprintf(stderr, "err: failed to find type info for variable %s\n", expression->operand);
            emit_il_var_result = NULL; return;
        }

        if ((operand_type_info->attributes & il_typeinfo_attributes_bitfield) != 0) {
            fprintf(stderr, "err: bit-field member access is not yet modeled in IL for %s\n", expression->operand);
            emit_il_var_result = NULL; return;
        }

        if ((operand_type_info->attributes & il_typeinfo_attributes_native_int) &&
            (expression->modifier & expression_operand_modifier_addressof)) {
            fprintf(stderr, "err: address-of on native int variables is not verifiable in IL for %s\n", expression->operand);
            emit_il_var_result = NULL; return;
        }
        if ((expression->modifier & expression_operand_modifier_addressof) &&
            (type_info->attributes & il_typeinfo_attributes_native_int) &&
            (operand_type_info->attributes & il_typeinfo_attributes_array) == 0) {
            fprintf(stderr, "err: converting the address of %s to a native int is not verifiable in IL\n", expression->operand);
            emit_il_var_result = NULL; return;
        }
        if ((expression->modifier & expression_operand_modifier_dereference) &&
            (operand_type_info->attributes & il_typeinfo_attributes_native_int)) {
            fprintf(stderr, "err: raw pointer dereference is not verifiable in IL for %s\n", expression->operand);
            emit_il_var_result = NULL; return;
        }

        // check if assignment
        if (extra & expression_extension_simple_assignment ||
            (expression->operator != NULL && strcmp(expression->operator, "=") == 0)) {
            local_is_simple_assignment = 1;
        }
        if (extra & expression_extension_assignment ||
            (expression->operator != NULL && is_assignment(expression->operator))) {
            local_is_assignment = 1;
        }

        if ((expression->left != NULL || expression->right != NULL) &&
            operand_type_info != NULL &&
            (operand_type_info->attributes & il_typeinfo_attributes_class) != 0) {
            il_typeinfo* member_owner_info = operand_type_info;

            if (member_owner_info->children == NULL) {
                il_typeinfo* resolved_owner_info = il_typeinfo_lookup(globals, member_owner_info->use_type_name);
                if (resolved_owner_info != NULL) {
                    member_owner_info = resolved_owner_info;
                }
            }

            if (member_owner_info != NULL &&
                (expression_targets_member_of_type(expression->left, member_owner_info) != 0 ||
                 ((expression->operator == NULL || !is_assignment(expression->operator)) &&
                  expression_targets_member_of_type(expression->right, member_owner_info) != 0))) {
                local_continue_member_chain = 1;
            }
        }

        if (local_is_assignment == 1) {
            il_typeinfo* store_target_info = operand_type_info;
            char store_target_class_name[128] = { 0 };

            strcpy_s(store_target_class_name, sizeof(store_target_class_name), local_class_name);

            if (local_continue_member_chain != 0 &&
                store_target_info != NULL &&
                is_managed_reference_type(store_target_info)) {
                il_typeinfo* nested_owner_info = store_target_info;
                il_typeinfo* nested_field_info = NULL;

                if (nested_owner_info->children == NULL) {
                    il_typeinfo* resolved_owner_info = il_typeinfo_lookup(globals, nested_owner_info->use_type_name);
                    if (resolved_owner_info != NULL) {
                        nested_owner_info = resolved_owner_info;
                    }
                }

                nested_field_info = expression_find_member_of_type(expression->left, nested_owner_info);
                if (nested_field_info == NULL) {
                    nested_field_info = expression_find_member_of_type(expression->right, nested_owner_info);
                }

                if (nested_field_info != NULL) {
                    store_target_info = nested_field_info;
                    sprintf_s(store_target_class_name, sizeof(store_target_class_name), "%s::", nested_owner_info->use_type_name);
                }
            }

            if (store_target_info != NULL) {
                local_implicit_target_type = store_target_info;
                strcpy_s(local_implicit_class_name, sizeof(local_implicit_class_name), store_target_class_name);
                if (store_target_info->owner_name != NULL && store_target_info->owner_name[0] != '\0') {
                    strcpy_s(local_implicit_target_name, sizeof(local_implicit_target_name), store_target_info->owner_name);
                }
                else if (expression->operand != NULL) {
                    strcpy_s(local_implicit_target_name, sizeof(local_implicit_target_name), expression->operand);
                }
            }
        }

        if ((operand_type_info->attributes & il_typeinfo_attributes_delegate) == 0 &&
            expression->function_parameters != NULL &&
            local_class_name[0] != '\0' &&
            !is_static_global_class(local_class_name) &&
            operand_type_info->children != NULL) {
            fprintf(stderr, "err: member call through non-delegate storage is not yet modeled correctly in IL for %s\n", expression->operand);
            emit_il_var_result = NULL; return;
        }

        if ((operand_type_info->attributes & il_typeinfo_attributes_delegate) == 0 &&
            expression->function_parameters != NULL &&
            operand_type_info->children != NULL &&
            operand_type_info->kind == il_typeinfo_kind_global) {
            il_typeinfo* call_function_type_info = operand_type_info;
            il_typeinfo* pal_function_type_info = NULL;
            const char* target_name = "Global";

            if (strcmp(expression->operand, "sizeof") == 0) {
                fprintf(stderr, "err: sizeof is not yet supported in IL\n");
                emit_il_var_result = NULL; return;
            }

            if ((operand_type_info->attributes & il_typeinfo_attributes_has_body) == 0 &&
                expression->operand != NULL &&
                expression->operand[0] != '\0' &&
                globals != NULL) {
                pal_function_type_info = emit_il_lookup_best_pal_function_type_for_call(expression->operand, expression, locals, globals);
                if (pal_function_type_info != NULL) {
                    target_name = EMIT_IL_PAL_NAME;
                    call_function_type_info = pal_function_type_info;
                }
            }

            if (emit_il_setup_for_method_call(
                    expression,
                    call_function_type_info,
                    locals,
                    globals,
                    param_types,
                    sizeof(param_types),
                    0 /*readonly*/) != 1) {
                fprintf(stderr, "err: failed to setup for method call %s\n", expression->operand);
                if (pal_function_type_info != NULL) {
                    il_typeinfo_destroy(pal_function_type_info);
                }
                emit_il_var_result = NULL; return;
            }

            emit_il_comment("call %s function %s", strcmp(target_name, "Global") == 0 ? "input" : "PAL", expression->operand);
            {
                char call_sig[512];
                if (emit_il_build_method_call_signature(
                        call_sig,
                        sizeof(call_sig),
                        call_function_type_info->use_type_name,
                        target_name,
                        expression->operand,
                        param_types) != 1) {
                fprintf(stderr, "err: failed to build call signature for %s\n", expression->operand);
                    if (pal_function_type_info != NULL) {
                        il_typeinfo_destroy(pal_function_type_info);
                    }
                emit_il_var_result = NULL; return;
                }
                emit_op_call(&g_emit_ctx, call_sig);
            }

            type_info = il_typeinfo_lookup(globals, call_function_type_info->use_type_name);
            if (type_info == NULL) {
                type_info = il_typeinfo_parse_il_typeinfo(NULL, call_function_type_info->use_type_name);
                if (type_info != NULL) {
                    il_typeinfo_collection_add(globals, type_info);
                }
            }
            if (type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for function return type %s\n", expression->operand);
                if (pal_function_type_info != NULL) {
                    il_typeinfo_destroy(pal_function_type_info);
                }
                emit_il_var_result = NULL; return;
            }
            if (pal_function_type_info != NULL) {
                il_typeinfo_destroy(pal_function_type_info);
            }
            emit_il_var_is_simple_assignment = local_is_simple_assignment;
            emit_il_var_is_assignment = local_is_assignment;
            emit_il_var_continue_member_chain = local_continue_member_chain;
            emit_il_var_early_return = 0;
            emit_il_var_implicit_target_type = local_implicit_target_type;
            strcpy_s(emit_il_var_implicit_class_name, sizeof(emit_il_var_implicit_class_name), local_implicit_class_name);
            strcpy_s(emit_il_var_implicit_target_name, sizeof(emit_il_var_implicit_target_name), local_implicit_target_name);
            strcpy_s(emit_il_var_class_name, sizeof(emit_il_var_class_name), local_class_name);
            emit_il_var_result = type_info; return;
        }

        if ((operand_type_info->attributes & il_typeinfo_attributes_delegate) == 0 &&
            (operand_type_info->attributes & il_typeinfo_attributes_has_body) != 0 &&
            operand_type_info->kind == il_typeinfo_kind_global &&
            operand_type_info->children != NULL &&
            expression->function_parameters == NULL) {
            fprintf(stderr, "err: bare function references are not yet supported in IL for %s\n", expression->operand);
            emit_il_var_result = NULL; return;
        }
        if (operand_type_info->kind == il_typeinfo_kind_global &&
            strcmp(operand_type_info->use_type_name, "void") == 0 &&
            expression->function_parameters == NULL) {
            fprintf(stderr, "err: unresolved void global reference %s requires a call\n", expression->operand);
            emit_il_var_result = NULL; return;
        }

        if (local_is_simple_assignment == 1 &&
            expression->function_parameters == NULL &&
            (expression->array_details == NULL || expression->array_details->length == 0) &&
            local_continue_member_chain == 0 &&
            (expression->modifier & (expression_operand_modifier_addressof |
                                     expression_operand_modifier_dereference)) == 0) {
            // Direct `target = value` assignments do not need the prior target value on the stack.
            // Skipping the load here keeps the evaluation stack balanced for the later stloc/stfld.
            type_info = operand_type_info;
            emit_il_var_is_simple_assignment = local_is_simple_assignment;
            emit_il_var_is_assignment = local_is_assignment;
            emit_il_var_continue_member_chain = local_continue_member_chain;
            emit_il_var_early_return = 0;
            emit_il_var_implicit_target_type = local_implicit_target_type;
            strcpy_s(emit_il_var_implicit_class_name, sizeof(emit_il_var_implicit_class_name), local_implicit_class_name);
            strcpy_s(emit_il_var_implicit_target_name, sizeof(emit_il_var_implicit_target_name), local_implicit_target_name);
            strcpy_s(emit_il_var_class_name, sizeof(emit_il_var_class_name), local_class_name);
            emit_il_var_result = type_info; return;
        }

        // emit the load
        if (operand_type_info->attributes & il_typeinfo_attributes_delegate) {
            // get parameter list (readonly!)
            if (emit_il_setup_for_method_call(
                    expression, 
                    operand_type_info, 
                    locals, 
                    globals, 
                    param_types, 
                    sizeof(param_types), 
                    1 /*readonly*/) != 1) {
                fprintf(stderr, "err: failed to setup for method call %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            // load token and function pointer
            emit_op_ldnull(&g_emit_ctx); // required for store
            {
                char sig[512];
                snprintf(sig, sizeof(sig), "%s %s%s(%s)", operand_type_info->use_type_name, local_class_name, expression->operand, param_types);
                emit_op_ldftn(&g_emit_ctx, sig);
            }
        }
        else if (operand_type_info->attributes & il_typeinfo_attributes_array) {
            int has_array_index = expression->array_details != NULL && expression->array_details->length > 0;
            il_typeinfo* indexed_type_info = operand_type_info;

            if (has_array_index) {
                emit_il_comment(
                    local_is_assignment == 1 ?
                        "resolve indexed assignment target in array %s" :
                        "resolve indexed array access in %s",
                    expression->operand);
            }
            else if ((expression->modifier & expression_operand_modifier_addressof) ||
                (type_info->attributes & il_typeinfo_attributes_native_int)) {
                emit_il_comment("treat array %s as a pointer-like value", expression->operand);
            }

            // need to emit the load and the index to the array
            if (emit_il_load(
                    expression->operand, 
                    emit_il_load_store_modifier_array, 
                    operand_type_info, 
                    local_class_name) != 1) {
                fprintf(stderr, "err: failed to emit load for variable %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            if (has_array_index) {
                indexed_type_info = emit_il_array_index_result_type(operand_type_info, globals);

                // emit the index to put the array on the virtual stack
                if (emit_il_array_index(expression, operand_type_info, locals, globals) != 1) {
                    fprintf(stderr, "err: failed to emit array index for variable %s\n", expression->operand);
                    emit_il_var_result = NULL; return;
                }

                // emit the load element unless the stack is expecting the element address
                if (local_is_assignment == 0) {
                    if (expression->modifier & expression_operand_modifier_addressof) {
                        char base_type_name[128] = { 0 };
                        emit_il_array_base_type_name(operand_type_info, base_type_name, sizeof(base_type_name));
                        // For managed class arrays, &array[i] is just ldelem.ref since
                        // classes are already reference types. ldelema is only for value types.
                        il_typeinfo* elem_type = emit_il_array_index_result_type(operand_type_info, globals);
                        if (elem_type != NULL && (elem_type->attributes & il_typeinfo_attributes_class)) {
                            emit_op_ldelem_ref(&g_emit_ctx);
                        }
                        else {
                            emit_op_ldelema(&g_emit_ctx, base_type_name);
                        }
                        if (type_info->attributes & il_typeinfo_attributes_native_int) {
                            emit_il_conversion(il_typeinfo_attributes_native_int);
                        }
                    }
                    else if (emit_il_load(
                        expression->operand, 
                        emit_il_load_store_modifier_array_element, 
                        operand_type_info, 
                        local_class_name) != 1) {
                        fprintf(stderr, "err: failed to emit load for variable %s\n", expression->operand);
                        emit_il_var_result = NULL; return;
                    }
                }
            }
            else if ((expression->modifier & expression_operand_modifier_addressof) ||
                (type_info->attributes & il_typeinfo_attributes_native_int)) {
                if (emit_il_array_decay_to_pointer(operand_type_info) != 1) {
                    fprintf(stderr, "err: failed to emit array decay for variable %s\n", expression->operand);
                    emit_il_var_result = NULL; return;
                }
            }

            type_info = indexed_type_info;
        }
        else if ((operand_type_info->attributes & il_typeinfo_attributes_string) &&
            expression->array_details != NULL &&
            expression->array_details->length > 0) {
            if (local_is_assignment == 1) {
                // Check for str[idx] = '\0' — string truncation pattern
                if (expression->right != NULL && is_nul_terminator_assignment_value(expression->right)) {
                    expression_def* index_expr = (expression_def*)list_get(expression->array_details, 0);
                    int is_zero_index = (index_expr != NULL &&
                        index_expr->kind == expression_kind_constant_number &&
                        index_expr->operand != NULL &&
                        string_to_numeric(index_expr->operand) == 0);

                    if (is_zero_index) {
                        emit_il_comment("string truncation at index 0 for %s (str[0] = '\\0' -> str = \"\")", expression->operand);
                        emit_op_ldstr(&g_emit_ctx, "");
                    }
                    else {
                        emit_il_comment("string truncation for %s (str[n] = '\\0' -> str.Substring(0, n))", expression->operand);
                        if (emit_il_load(
                                expression->operand,
                                emit_il_load_store_modifier_none,
                                operand_type_info,
                                local_class_name) != 1) {
                            fprintf(stderr, "err: failed to emit load for string truncation of %s\n", expression->operand);
                            emit_il_var_result = NULL; return;
                        }
                        emit_op_ldc_i4(&g_emit_ctx, 0);
                        if (emit_il_array_index(expression, operand_type_info, locals, globals) != 1) {
                            fprintf(stderr, "err: failed to emit truncation index for %s\n", expression->operand);
                            emit_il_var_result = NULL; return;
                        }
                        emit_il_conversion(il_typeinfo_attributes_32bits);
                        emit_op_call(&g_emit_ctx, "instance string [mscorlib]System.String::Substring(int32, int32)");
                    }

                    // dup so the assignment leaves a value on the stack
                    emit_op_dup(&g_emit_ctx);
                    // store the truncated string back
                    if (emit_il_store(
                            expression->operand,
                            emit_il_load_store_modifier_none,
                            operand_type_info,
                            local_class_name) != 1) {
                        fprintf(stderr, "err: failed to store truncated string for %s\n", expression->operand);
                        emit_il_var_result = NULL; return;
                    }
                    type_info = operand_type_info;
                    emit_il_var_is_simple_assignment = local_is_simple_assignment;
                    emit_il_var_is_assignment = local_is_assignment;
                    emit_il_var_continue_member_chain = local_continue_member_chain;
                    emit_il_var_early_return = 1;
                    emit_il_var_implicit_target_type = local_implicit_target_type;
                    strcpy_s(emit_il_var_implicit_class_name, sizeof(emit_il_var_implicit_class_name), local_implicit_class_name);
                    strcpy_s(emit_il_var_implicit_target_name, sizeof(emit_il_var_implicit_target_name), local_implicit_target_name);
                    strcpy_s(emit_il_var_class_name, sizeof(emit_il_var_class_name), local_class_name);
                    emit_il_var_result = type_info; return;
                }

                fprintf(stderr, "err: string element mutation is not verifiable in IL for %s; rewrite this to use a mutable char[] buffer or an explicit helper instead of modifying a char* in place, and remove redundant terminator writes when the intent is only to re-apply '\\0'\n", expression->operand);
                emit_il_var_result = NULL; return;
            }
            if ((expression->modifier & expression_operand_modifier_addressof) != 0) {
                fprintf(stderr, "err: string element mutation is not verifiable in IL for %s; rewrite this to use a mutable char[] buffer or an explicit helper instead of modifying a char* in place, and remove redundant terminator writes when the intent is only to re-apply '\\0'\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            emit_il_comment("resolve indexed character access in string %s", expression->operand);
            if (emit_il_load(
                    expression->operand,
                    emit_il_load_store_modifier_none,
                    operand_type_info,
                    local_class_name) != 1) {
                fprintf(stderr, "err: failed to emit load for string variable %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            if (emit_il_array_index(expression, operand_type_info, locals, globals) != 1) {
                fprintf(stderr, "err: failed to emit string index for variable %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            emit_op_call(&g_emit_ctx, "char PALIL::safe_char_at(string, int32)");
            type_info = emit_il_char_result_type(globals);
            if (type_info == NULL) {
                fprintf(stderr, "err: failed to resolve char type for string indexing\n");
                emit_il_var_result = NULL; return;
            }
        }
        else if ((operand_type_info->attributes & il_typeinfo_attributes_string) &&
                 (operand_type_info->attributes & il_typeinfo_attributes_byref) == 0 &&
                 (expression->modifier & expression_operand_modifier_dereference) != 0) {
            // For char** locals (source_dereference_count >= 2), dereference
            // in C unwraps one pointer level (char** → char*).  In IL, the
            // type is already string (char* absorbed), so the deref is a no-op:
            // just load the value.
            if (operand_type_info->source_dereference_count >= 2) {
                emit_il_comment("pointer-level dereference (no-op) for %s", expression->operand);
                if (emit_il_load(
                        expression->operand,
                        emit_il_load_store_modifier_none,
                        operand_type_info,
                        local_class_name) != 1) {
                    fprintf(stderr, "err: failed to emit load for pointer-level dereference %s\n", expression->operand);
                    emit_il_var_result = NULL; return;
                }
                type_info = operand_type_info;
                emit_il_var_is_simple_assignment = local_is_simple_assignment;
                emit_il_var_is_assignment = local_is_assignment;
                emit_il_var_continue_member_chain = local_continue_member_chain;
                emit_il_var_early_return = 1;
                emit_il_var_implicit_target_type = local_implicit_target_type;
                strcpy_s(emit_il_var_implicit_class_name, sizeof(emit_il_var_implicit_class_name), local_implicit_class_name);
                strcpy_s(emit_il_var_implicit_target_name, sizeof(emit_il_var_implicit_target_name), local_implicit_target_name);
                strcpy_s(emit_il_var_class_name, sizeof(emit_il_var_class_name), local_class_name);
                emit_il_var_result = type_info; return;
            }
            if (local_is_assignment == 1) {
                // Check for *str = '\0' — equivalent to str[0] = '\0' → str = ""
                if (expression->right != NULL && is_nul_terminator_assignment_value(expression->right)) {
                    emit_il_comment("string clear via dereference for %s (*str = '\\0' -> str = \"\")", expression->operand);
                    emit_op_ldstr(&g_emit_ctx, "");
                    emit_op_dup(&g_emit_ctx);
                    if (emit_il_store(
                            expression->operand,
                            emit_il_load_store_modifier_none,
                            operand_type_info,
                            local_class_name) != 1) {
                        fprintf(stderr, "err: failed to store cleared string for %s\n", expression->operand);
                        emit_il_var_result = NULL; return;
                    }
                    type_info = operand_type_info;
                    emit_il_var_is_simple_assignment = local_is_simple_assignment;
                    emit_il_var_is_assignment = local_is_assignment;
                    emit_il_var_continue_member_chain = local_continue_member_chain;
                    emit_il_var_early_return = 1;
                    emit_il_var_implicit_target_type = local_implicit_target_type;
                    strcpy_s(emit_il_var_implicit_class_name, sizeof(emit_il_var_implicit_class_name), local_implicit_class_name);
                    strcpy_s(emit_il_var_implicit_target_name, sizeof(emit_il_var_implicit_target_name), local_implicit_target_name);
                    strcpy_s(emit_il_var_class_name, sizeof(emit_il_var_class_name), local_class_name);
                    emit_il_var_result = type_info; return;
                }

                fprintf(stderr, "err: dereferenced string mutation is not verifiable in IL for %s; rewrite this to use indexed access on a mutable char[] buffer instead of *text writes, and remove redundant terminator writes when the intent is only to re-apply '\\0'\n", expression->operand);
                emit_il_var_result = NULL; return;
            }
            if ((expression->modifier & expression_operand_modifier_addressof) != 0) {
                fprintf(stderr, "err: taking the address of a dereferenced string character is not verifiable in IL for %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            emit_il_comment("resolve dereferenced character access in string %s", expression->operand);
            if (emit_il_load(
                    expression->operand,
                    emit_il_load_store_modifier_none,
                    operand_type_info,
                    local_class_name) != 1) {
                fprintf(stderr, "err: failed to emit load for dereferenced string variable %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            if (emit_il_emit_string_first_char_or_zero() != 1) {
                fprintf(stderr, "err: failed to emit first-character load for string %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }
            type_info = emit_il_char_result_type(globals);
            if (type_info == NULL) {
                fprintf(stderr, "err: failed to resolve char type for string dereference\n");
                emit_il_var_result = NULL; return;
            }
        }
        else if (local_is_simple_assignment == 1 && local_continue_member_chain == 0) {
            // eg. a = 1; (but not a*=1)
            //   NOT a *= 1;
            //   NOT *a = 1; // a storage must be loaded onto the stack
            // do not emit the load, this is just an assignment

            if (expression->modifier & expression_operand_modifier_dereference) {
                // emit the load of only the variable and not indirection
                // remove deference from the modifiers
                // For string[] params (from char**), load the array + push index 0
                // for subsequent stelem.ref.
                // For byref params, suppress auto-deref so the managed pointer
                // stays on the stack for the subsequent stind.ref.
                emit_il_load_store_modifier deref_target_modifier = emit_il_load_store_modifier_none;
                if (operand_type_info->attributes & il_typeinfo_attributes_byref) {
                    deref_target_modifier = emit_il_load_store_modifier_byref_address;
                }
                if (emit_il_load(
                        expression->operand, 
                        deref_target_modifier, 
                        operand_type_info, 
                        local_class_name) != 1) {
                    fprintf(stderr, "err: failed to emit load for variable %s\n", expression->operand);
                    emit_il_var_result = NULL; return;
                }
            }
        }
        else {
            emit_il_load_store_modifier load_modifier = emit_il_load_store_modifier_none;

            if (expression->modifier & expression_operand_modifier_dereference) {
                load_modifier |= emit_il_load_store_modifier_dereference;
            }
            if (expression->modifier & expression_operand_modifier_addressof) {
                // For &obj->field chains on managed reference types, the
                // address must target the leaf field (ldflda), not the root
                // variable (ldloca).  Defer the address modifier to the leaf
                // when the member chain continues and the owner is a class.
                if (local_continue_member_chain != 0 &&
                    is_managed_reference_type(operand_type_info)) {
                    // Do not apply address here; the leaf will apply ldflda
                    // via the byref_address flag propagated through extra.
                }
                else {
                    load_modifier |= emit_il_load_store_modifier_address;
                    if (extra & expression_extension_byref_address) {
                        load_modifier |= emit_il_load_store_modifier_byref_address;
                    }
                }
            }
            // Leaf of a member chain for a byref parameter: the root
            // deferred the address, so apply it here (ldflda).
            else if ((extra & expression_extension_byref_address) &&
                     (extra & expression_extension_member_access) &&
                     local_continue_member_chain == 0) {
                load_modifier |= emit_il_load_store_modifier_address;
                load_modifier |= emit_il_load_store_modifier_byref_address;
            }
            // Byref parameter passed directly to another byref parameter:
            // suppress auto-deref so the managed pointer passes through.
            else if ((extra & expression_extension_byref_address) &&
                     (operand_type_info->attributes & il_typeinfo_attributes_byref)) {
                load_modifier |= emit_il_load_store_modifier_byref_address;
            }

            {
                int has_inc_dec_modifier =
                    (expression->modifier & (expression_operand_modifier_pre_increment |
                                             expression_operand_modifier_pre_decrement |
                                             expression_operand_modifier_post_increment |
                                             expression_operand_modifier_post_decrement)) != 0;
                // For nested chains like a->b->c |= val, only the LEAF
                // field (c) needs the owning-object dup.  Intermediate
                // nodes (b) whose operator is -> or . continue the chain
                // and their parent instance is never consumed by stfld.
                int is_intermediate_chain =
                    expression->operator != NULL &&
                    (strcmp(expression->operator, "->") == 0 ||
                     strcmp(expression->operator, ".") == 0);
                if ((local_is_assignment == 1 || has_inc_dec_modifier) &&
                    local_is_simple_assignment == 0 &&
                    !is_intermediate_chain &&
                    operand_type_info->kind == il_typeinfo_kind_field &&
                    local_class_name[0] != '\0' &&
                    !is_static_global_class(local_class_name) &&
                    (load_modifier & emit_il_load_store_modifier_address) == 0 &&
                    (load_modifier & emit_il_load_store_modifier_dereference) == 0) {
                    emit_il_comment("keep the owning object on the stack for the compound field store");
                    emit_op_dup(&g_emit_ctx);
                }
            }

            // emit the load
            if (emit_il_load(
                    expression->operand, 
                    load_modifier,
                    operand_type_info, 
                    local_class_name) != 1) {
                fprintf(stderr, "err: failed to emit load for variable %s\n", expression->operand);
                emit_il_var_result = NULL; return;
            }

            if ((expression->modifier & expression_operand_modifier_addressof) &&
                (type_info->attributes & il_typeinfo_attributes_native_int)) {
                emit_il_conversion(il_typeinfo_attributes_native_int);
            }
        }

        // update type_info
        // Skip when the element/character type was already resolved by
        // array indexing (char[] keeps element type) or string indexing/
        // dereference (string keeps char result type from get_Chars).
        {
            int string_element_access =
                (operand_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
                (operand_type_info->attributes & il_typeinfo_attributes_byref) == 0 &&
                ((expression->array_details != NULL && expression->array_details->length > 0) ||
                 (expression->modifier & expression_operand_modifier_dereference) != 0);
            if ((operand_type_info->attributes & il_typeinfo_attributes_array) == 0 &&
                !string_element_access) {
                type_info = operand_type_info;
            }
        }
    }
    emit_il_var_is_simple_assignment = local_is_simple_assignment;
    emit_il_var_is_assignment = local_is_assignment;
    emit_il_var_continue_member_chain = local_continue_member_chain;
    emit_il_var_early_return = 0;
    emit_il_var_implicit_target_type = local_implicit_target_type;
    strcpy_s(emit_il_var_implicit_class_name, sizeof(emit_il_var_implicit_class_name), local_implicit_class_name);
    strcpy_s(emit_il_var_implicit_target_name, sizeof(emit_il_var_implicit_target_name), local_implicit_target_name);
    strcpy_s(emit_il_var_class_name, sizeof(emit_il_var_class_name), local_class_name);
    emit_il_var_result = type_info; return;
}

// Sets emit_il_fn_call_member_chain if the function result feeds a member access.
static il_typeinfo* emit_il_expr_function_call(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals,
        expression_extensions extra,
        const char* class_name) {

    il_typeinfo* operand_type_info = NULL;
    il_typeinfo* function_type_info = NULL;
    il_typeinfo* fptr_type_info = NULL;
    char param_types[256] = {0};
    char fn_class_name[128] = {0};

    if (class_name[0] != '\0') {
        strcpy_s(fn_class_name, sizeof(fn_class_name), class_name);
    }

    if (expression->operand != NULL && strcmp(expression->operand, "sizeof") == 0) {
        fprintf(stderr, "err: sizeof is not yet supported in IL\n");
        return NULL;
    }

    // get the type info for this function
    if ((type_info->attributes & il_typeinfo_attributes_delegate) != 0) {
        // this is a delegate invocation
        operand_type_info = il_typeinfo_lookup(globals, type_info->use_type_name);
        if (operand_type_info != NULL) {
            // check if this is a method of the class
            if (operand_type_info->children != NULL && operand_type_info->children->length > 0) {
                // lookup method
                function_type_info = il_typeinfo_lookup_child(operand_type_info, expression->operand);

                if (function_type_info != NULL) {
                    // add the class name to the type
                    sprintf_s(fn_class_name, sizeof(fn_class_name), "%s::", operand_type_info->use_type_name);
                }
            }
            else {
                // as a delegate the function_typeinfo is the operand
                function_type_info = operand_type_info;
            }
        }

        if (function_type_info != NULL) {
             // get the type information for the function pointer to get the return type
            fptr_type_info = il_typeinfo_lookup(globals, function_type_info->use_type_name);
            if (fptr_type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for function pointer %s\n", expression->operand);
                return NULL;
            }

            // load this variable
            if (emit_il_load(
                    expression->operand, 
                    expression->modifier & expression_operand_modifier_dereference ? emit_il_load_store_modifier_dereference : emit_il_load_store_modifier_none, 
                    (type_info->attributes & il_typeinfo_attributes_delegate) ? type_info : function_type_info, 
                    fn_class_name) != 1) {
                fprintf(stderr, "err: failed to emit load for variable %s\n", expression->operand);
                return NULL;
            }

            // check if array
            if (expression->array_details != NULL && expression->array_details->length > 0) {
                if (emit_il_array_index(expression, operand_type_info, locals, globals) != 1) {
                    fprintf(stderr, "err: failed to emit array index for variable %s\n", expression->operand);
                    return NULL;
                }

                // emit the load
                if (emit_il_load(
                        expression->operand, 
                        emit_il_load_store_modifier_array_element, 
                        (type_info->attributes & il_typeinfo_attributes_delegate) ? type_info : function_type_info, 
                        fn_class_name) != 1) {
                    fprintf(stderr, "err: failed to emit load for variable %s\n", expression->operand);
                    return NULL;
                }
            }

            // setup the arguments for the method call
            if (emit_il_setup_for_method_call(expression, fptr_type_info, locals, globals, param_types, sizeof(param_types), 0 /*readonly*/) != 1) {
                fprintf(stderr, "err: failed to setup for method call %s\n", expression->operand);
                return NULL;
            }

            // emit the call (always through a delegate)
            emit_il_comment("invoke delegate %s", expression->operand);
            {
                char call_sig[512];
                if (emit_il_build_delegate_invoke_signature(
                        call_sig,
                        sizeof(call_sig),
                        fptr_type_info->use_type_name,
                        function_type_info->use_type_name,
                        param_types) != 1) {
                    fprintf(stderr, "err: failed to build delegate call signature for %s\n", expression->operand);
                    return NULL;
                }
                emit_op_callvirt(&g_emit_ctx, call_sig);
            }

            // set type info
            type_info = fptr_type_info;
        }
    }

    // check for a global function
    if (function_type_info == NULL) {
        function_type_info = il_typeinfo_lookup(globals, expression->operand);

        if (function_type_info == NULL) {
            if ((expression->left != NULL && expression_contains_member_access(expression->left) != 0) ||
                (fn_class_name[0] != '\0' && !is_static_global_class(fn_class_name))) {
                fprintf(stderr, "err: member or indirect call %s is not yet modeled correctly in IL\n", expression->operand);
                return NULL;
            }
            emit_il_pal_call_error = 0;
            type_info = emit_il_try_external_pal_call(expression, type_info, locals, globals);
            if (emit_il_pal_call_error != 0) {
                emit_il_pal_call_error = 0;
                return NULL;
            }
            if (type_info != NULL) {
                // successful external call — done
                goto done;
            }
            fprintf(stderr, "err: failed to find type info for function %s\n", expression->operand);
            return NULL;
        }

        {
            il_typeinfo* call_function_type_info = function_type_info;
            il_typeinfo* pal_function_type_info = NULL;
            const char* target_name = "Global";

            if ((function_type_info->attributes & il_typeinfo_attributes_has_body) == 0 &&
                expression->operand != NULL &&
                standard_lib_lookup_function(expression->operand) == standard_lib_function_format_varargs) {
                target_name = EMIT_IL_PAL_NAME;
            }
            else if ((function_type_info->attributes & il_typeinfo_attributes_has_body) == 0 &&
                expression->operand != NULL &&
                expression->operand[0] != '\0' &&
                globals != NULL) {
                pal_function_type_info = emit_il_lookup_best_pal_function_type_for_call(expression->operand, expression, locals, globals);
                if (pal_function_type_info != NULL) {
                    target_name = EMIT_IL_PAL_NAME;
                    call_function_type_info = pal_function_type_info;
                }
            }
            if (pal_function_type_info == NULL && strcmp(target_name, EMIT_IL_PAL_NAME) == 0) {
                pal_function_type_info = emit_il_lookup_pal_function_type(expression->operand, globals);
                if (pal_function_type_info != NULL) {
                    call_function_type_info = pal_function_type_info;
                }
            }

            // setup the arguments for the method call
            if (emit_il_setup_for_method_call(expression, call_function_type_info, locals, globals, param_types, sizeof(param_types), 0 /*readonly*/) != 1) {
                fprintf(stderr, "err: failed to setup for method call %s\n", expression->operand);
                if (pal_function_type_info != NULL) {
                    il_typeinfo_destroy(pal_function_type_info);
                }
                return NULL;
            }

            // emit call
            emit_il_comment("call %s function %s", strcmp(target_name, "Global") == 0 ? "input" : "PAL", expression->operand);
            {
                char call_sig[512];
                if (emit_il_build_method_call_signature(
                        call_sig,
                        sizeof(call_sig),
                        call_function_type_info->use_type_name,
                        target_name,
                        expression->operand,
                        param_types) != 1) {
                    fprintf(stderr, "err: failed to build call signature for %s\n", expression->operand);
                    if (pal_function_type_info != NULL) {
                        il_typeinfo_destroy(pal_function_type_info);
                    }
                    return NULL;
                }
                emit_op_call(&g_emit_ctx, call_sig);
            }

            // update type info based on the return type
            type_info = il_typeinfo_lookup(globals, call_function_type_info->use_type_name);
            if (type_info == NULL) {
                type_info = il_typeinfo_parse_il_typeinfo(NULL, call_function_type_info->use_type_name);
                if (type_info != NULL) {
                    il_typeinfo_collection_add(globals, type_info);
                }
            }
            if (type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for function return type %s\n", expression->operand);
                if (pal_function_type_info != NULL) {
                    il_typeinfo_destroy(pal_function_type_info);
                }
                return NULL;
            }

            if (pal_function_type_info != NULL) {
                il_typeinfo_destroy(pal_function_type_info);
            }
        }
    }

done:
    // if the function result feeds a member access, mark the chain
    if (expression->operator != NULL &&
        (strcmp(expression->operator, "->") == 0 || strcmp(expression->operator, ".") == 0)) {
        emit_il_fn_call_member_chain = 1;
    }
    return type_info;
}

static il_typeinfo* emit_il_expr_constant(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* globals,
        expression_extensions extra) {
    switch (expression->kind) {
    case expression_kind_constant_number:
        {
        // Null pointer constant: 0 used where a reference type is expected.
        if (is_managed_reference_type(type_info) &&
            (extra & expression_extension_array_size) == 0 &&
            expression->operand != NULL &&
            expression->left == NULL && expression->right == NULL &&
            string_to_numeric(expression->operand) == 0) {
            emit_op_ldnull(&g_emit_ctx);
            return type_info;
        }
        const char* literal_type_name = "int";
        char real[64] = {0};
        if (strpbrk(expression->operand, ".eE") != NULL) {
            int is_float32_literal = 0;
            strcpy_s(real, sizeof(real), expression->operand);
            if (real[strlen(real) - 1] == 'f' || real[strlen(real) - 1] == 'F') {
                real[strlen(real) - 1] = '\0';
                is_float32_literal = 1;
            }
            literal_type_name = is_float32_literal ? "float" : "double";
            if (is_float32_literal) {
                emit_op_ldc_r4(&g_emit_ctx, real);
            } else {
                emit_op_ldc_r8(&g_emit_ctx, real);
            }
        }
        else {
            const char* integer_suffix = "i4";
            long long hex_value = string_to_numeric(expression->operand);
            if ((type_info->attributes & il_typeinfo_attributes_real) == 0 &&
                (type_info->attributes & il_typeinfo_attributes_64bits) != 0 &&
                (type_info->attributes & il_typeinfo_attributes_native_int) == 0) {
                integer_suffix = "i8";
            }
            if (strcmp(integer_suffix, "i8") == 0) {
                literal_type_name = "long long";
            }

            if (strcmp(integer_suffix, "i8") == 0) {
                emit_op_ldc_i8(&g_emit_ctx, hex_value);
            } else {
                if (hex_value < 0) {
                    emit_op_ldc_i4(&g_emit_ctx, (int)hex_value);
                } else {
                    char buf[32];
                    snprintf(buf, sizeof(buf), "0x%llX", hex_value);
                    emit_op_ldc_i4_raw(&g_emit_ctx, buf);
                }
            }
        }

        il_typeinfo* operand_type_info = il_typeinfo_lookup(globals, (char*)literal_type_name);
        if (operand_type_info == NULL) {
            operand_type_info = il_typeinfo_parse_il_typeinfo(NULL, (char*)literal_type_name);
            if (operand_type_info == NULL) {
                fprintf(stderr, "err: failed to parse type info for constant %s\n", expression->operand);
                return NULL;
            }
            il_typeinfo_collection_add(globals, operand_type_info);
        }
        return operand_type_info;
        }

    case expression_kind_constant_string:
        {
        char escaped_string[1024] = {0};
        escape_emit_il_string_literal(expression->operand, escaped_string, sizeof(escaped_string));
        emit_op_ldstr(&g_emit_ctx, escaped_string);
        il_typeinfo* string_type = il_typeinfo_lookup(globals, "string");
        if (string_type != NULL) {
            return string_type;
        }
        return type_info;
        }

    case expression_kind_constant_character:
        char_to_numeric(expression->operand);
        emit_op_ldc_i4(&g_emit_ctx, char_to_numeric(expression->operand));
        return type_info;

    default:
        return NULL;
    }
}

static il_typeinfo* emit_il_expr_array_init(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals) {
    if ((type_info->attributes & il_typeinfo_attributes_class) != 0 &&
        (type_info->attributes & il_typeinfo_attributes_array) == 0) {
        if (emit_il_class_initializer(expression, type_info, locals, globals) != 1) {
            fprintf(stderr, "err: failed to emit class initialization for %s\n", type_info->use_type_name);
            return NULL;
        }
        return type_info;
    }

    if (expression->left != NULL || expression->right != NULL) {
        fprintf(stderr, "err: invalid array initalization\n");
        return NULL;
    }
    if (expression->array_details == NULL) {
        return type_info;
    }

    if (type_info->kind != il_typeinfo_kind_global && type_info->kind != il_typeinfo_kind_local) {
        fprintf(stderr, "err: invalid type information for array initialization\n");
        return NULL;
    }

    if (emit_il_array_default_values(expression, type_info, locals, globals) != 1) {
        fprintf(stderr, "err: failed to emit array initialization\n");
        return NULL;
    }
    return type_info;
}

static il_typeinfo* emit_il_expr_compound(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals,
        expression_extensions extra) {
    if (expression->left != NULL) {
        fprintf(stderr, "err: compound expression is not supported in IL\n");
        return NULL;
    }

    il_typeinfo* compound_type_info = emit_il_expression(
            expression->right,
            type_info,
            locals,
            globals,
            extra);
    if (compound_type_info == NULL) {
        fprintf(stderr, "err: failed to emit right expression\n");
        return NULL;
    }

    if (emit_il_for_modifer(expression, compound_type_info, "") != 1) {
        fprintf(stderr, "err: failed to emit prefix modifier for variable %s\n", expression->operand);
        return NULL;
    }

    return compound_type_info;
}

static il_typeinfo* emit_il_expr_operator_and_assignment(
        expression_def* expression,
        il_typeinfo* type_info,
        il_typeinfo* original_type_info,
        il_typeinfo* left_stack_type_info,
        const char* initial_class_name,
        il_typeinfo_collection* locals,
        il_typeinfo_collection* globals) {
    char class_name[128] = {0};
    strcpy_s(class_name, sizeof(class_name), initial_class_name);

    char* operator = expression->operator;
    expression_def* assignment_expression = expression;

    int preserve_assignment_value = 0;
    char resolved_member_class_name[128] = { 0 };
    char assignment_target_name[128] = { 0 };
    il_typeinfo* operator_left_type_info = left_stack_type_info;
    il_typeinfo* operator_right_type_info = expression->right != NULL ? lookup_type_info_by_expression(expression->right, locals, globals) : NULL;
    int can_model_string_pointer_operator = emit_il_can_model_string_pointer_operator(operator, operator_left_type_info, operator_right_type_info);
    int handled_string_pointer_operator = 0;
    il_typeinfo* operand_type_info = NULL;

    if (strcmp(operator, "=") == 0 &&
        expression->left != NULL &&
        operator_left_type_info != NULL &&
        (operator_left_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
        expression->left->array_details != NULL &&
        expression->left->array_details->length > 0 &&
        is_nul_terminator_assignment_value(expression->right) != 0) {
        il_typeinfo* assignment_storage_type_info = NULL;
        char assignment_storage_class_name[128] = { 0 };
        char assignment_storage_target_name[128] = { 0 };

        if (expression_has_addressable_storage_root(expression->left) != 0) {
            il_typeinfo* assignment_owner_type_info = resolve_assignment_owner_type_info(
                expression->left,
                original_type_info,
                locals,
                globals);
            assignment_storage_type_info = resolve_member_chain_target(
                globals,
                assignment_owner_type_info,
                expression->left,
                assignment_storage_class_name,
                sizeof(assignment_storage_class_name),
                assignment_storage_target_name,
                sizeof(assignment_storage_target_name));
        }

        if (assignment_storage_type_info == NULL &&
            expression->left->operand != NULL) {
            assignment_storage_type_info = il_typeinfo_lookup(locals, expression->left->operand);
            if (assignment_storage_type_info == NULL) {
                assignment_storage_type_info = il_typeinfo_lookup(globals, expression->left->operand);
            }
        }

        if (is_char_buffer_array_type(assignment_storage_type_info) == 0) {
            fprintf(stderr, "err: writing a '\\0' terminator into managed string storage is not verifiable in IL; managed strings are already terminated, so remove this write or switch the data flow to a mutable char[] buffer when in-place edits are required\n");
            return NULL;
        }
    }

    if ((strcmp(operator, "+") == 0 || strcmp(operator, "-") == 0) &&
        expression->left != NULL) {
        int left_blocks_arithmetic = operator_left_type_info != NULL &&
            ((operator_left_type_info->attributes & (il_typeinfo_attributes_array | il_typeinfo_attributes_string)) != 0 ||
             (((operator_left_type_info->attributes & il_typeinfo_attributes_class) != 0) &&
              expression_contains_member_access(expression->left) == 0));
        int right_blocks_arithmetic = operator_right_type_info != NULL &&
            ((operator_right_type_info->attributes & (il_typeinfo_attributes_array | il_typeinfo_attributes_string)) != 0 ||
             (((operator_right_type_info->attributes & il_typeinfo_attributes_class) != 0) &&
              expression_contains_member_access(expression->right) == 0));

        if ((left_blocks_arithmetic || right_blocks_arithmetic) &&
            can_model_string_pointer_operator == 0) {
            fprintf(stderr, "err: pointer-style arithmetic on managed references is not verifiable in IL (%s %s %s); rewrite this logic to use an explicit integer index or slice helper instead of incrementing raw char* values\n",
                operator_left_type_info != NULL ? operator_left_type_info->use_type_name : "<null>",
                operator,
                operator_right_type_info != NULL ? operator_right_type_info->use_type_name : "<null>");
            return NULL;
        }

        if (strcmp(operator, "-") == 0 &&
            operator_left_type_info != NULL &&
            operator_right_type_info != NULL &&
            (operator_left_type_info->attributes & il_typeinfo_attributes_native_int) != 0 &&
            (operator_right_type_info->attributes & il_typeinfo_attributes_native_int) != 0 &&
            can_model_string_pointer_operator == 0) {
            fprintf(stderr, "err: raw pointer difference is not yet modeled correctly in IL; rewrite this as explicit index or length math on the original buffer\n");
            return NULL;
        }
    }

    if ((strcmp(operator, "<") == 0 ||
         strcmp(operator, "<=") == 0 ||
         strcmp(operator, ">") == 0 ||
         strcmp(operator, ">=") == 0) &&
        expression->left != NULL) {
        int left_blocks_ordering = operator_left_type_info != NULL &&
            ((operator_left_type_info->attributes & (il_typeinfo_attributes_array | il_typeinfo_attributes_string)) != 0 ||
             (((operator_left_type_info->attributes & il_typeinfo_attributes_class) != 0) &&
              expression_contains_member_access(expression->left) == 0));
        int right_blocks_ordering = operator_right_type_info != NULL &&
            ((operator_right_type_info->attributes & (il_typeinfo_attributes_array | il_typeinfo_attributes_string)) != 0 ||
             (((operator_right_type_info->attributes & il_typeinfo_attributes_class) != 0) &&
              expression_contains_member_access(expression->right) == 0));

        if ((left_blocks_ordering || right_blocks_ordering) &&
            can_model_string_pointer_operator == 0) {
            fprintf(stderr, "err: pointer-style ordering comparison on managed references is not verifiable in IL (%s %s %s); rewrite this as an explicit integer index comparison within the same buffer\n",
                operator_left_type_info != NULL ? operator_left_type_info->use_type_name : "<null>",
                operator,
                operator_right_type_info != NULL ? operator_right_type_info->use_type_name : "<null>");
            return NULL;
        }

        if (operator_left_type_info != NULL &&
            operator_right_type_info != NULL &&
            (operator_left_type_info->attributes & il_typeinfo_attributes_native_int) != 0 &&
            (operator_right_type_info->attributes & il_typeinfo_attributes_native_int) != 0 &&
            can_model_string_pointer_operator == 0) {
            fprintf(stderr, "err: raw pointer ordering comparison is not yet modeled correctly in IL; rewrite this as an integer index comparison within the same buffer\n");
            return NULL;
        }
    }

    // get assignment type info
    operand_type_info = NULL;
    if (is_assignment(operator)) {
        if (expression->left != NULL &&
            expression_has_addressable_storage_root(expression->left) != 0) {
            il_typeinfo* assignment_owner_type_info = resolve_assignment_owner_type_info(
                expression->left,
                original_type_info,
                locals,
                globals);
            il_typeinfo* resolved_member_field = resolve_member_chain_target(
                globals,
                assignment_owner_type_info,
                expression->left,
                resolved_member_class_name,
                sizeof(resolved_member_class_name),
                assignment_target_name,
                sizeof(assignment_target_name));

            if (resolved_member_field != NULL &&
                resolved_member_field->kind == il_typeinfo_kind_field) {
                if ((resolved_member_field->attributes & il_typeinfo_attributes_bitfield) != 0) {
                    fprintf(stderr, "err: bit-field member access is not yet modeled in IL for %s\n", expression->operand != NULL ? expression->operand : assignment_target_name);
                    return NULL;
                }
                operand_type_info = resolved_member_field;
                strcpy_s(class_name, sizeof(class_name), resolved_member_class_name);
            }
        }

        if (class_name[0] != '\0' &&
            expression->operand != NULL &&
            !is_static_global_class(class_name)) {
            char owner_type_name[128] = { 0 };
            int owner_length = 0;
            {
                int idx = 0;
                while (class_name[idx] != '\0' && !(class_name[idx] == ':' && class_name[idx + 1] == ':')) {
                    idx++;
                }
                owner_length = idx;
            }

            if (owner_length > 0 && owner_length < (int)sizeof(owner_type_name)) {
                strncpy_s(owner_type_name, sizeof(owner_type_name), class_name, owner_length);
                owner_type_name[owner_length] = '\0';

                il_typeinfo* owner_type_info = il_typeinfo_lookup(globals, owner_type_name);
                if (owner_type_info != NULL) {
                    operand_type_info = il_typeinfo_lookup_child(owner_type_info, expression->operand);
                    if (operand_type_info != NULL) {
                        strcpy_s(resolved_member_class_name, sizeof(resolved_member_class_name), class_name);
                    }
                }
            }
        }

        preserve_assignment_value = assignment_preserves_value(assignment_expression);

        if (expression->operand != NULL) {
            int is_indexed_assignment = expression->array_details != NULL && expression->array_details->length > 0;
            if (strcmp(operator, "=") == 0) {
                emit_il_comment(
                    is_indexed_assignment ?
                        "perform assignment into indexed element of %s" :
                        "perform assignment into %s",
                    expression->operand);
            }
            else {
                emit_il_comment(
                    is_indexed_assignment ?
                        "perform %s assignment on indexed element of %s" :
                        "perform %s assignment on %s",
                    operator,
                    expression->operand);
            }
        }
        // assignment operator

        if (expression->left != NULL) {
            int is_pre_resolved_member_field =
                operand_type_info != NULL &&
                operand_type_info->kind == il_typeinfo_kind_field &&
                resolved_member_class_name[0] != '\0' &&
                (expression->left == NULL ||
                 expression->left->array_details == NULL ||
                 expression->left->array_details->length == 0);

            // For member-access targets like `r.topLeft.x = 5`, the recursive member
            // walk has already loaded the correct owning object and resolved the final
            // field metadata. Rebinding through `expression->left` here would target the
            // container field (`topLeft`) instead of the leaf (`x`).
            if (is_pre_resolved_member_field == 0) {
                // check if this is part of a class
                if (original_type_info->attributes & il_typeinfo_attributes_class) {
                    // get the class type info
                    il_typeinfo* class_type_info = il_typeinfo_lookup(globals, original_type_info->use_type_name);

                    if (class_type_info == NULL) {
                        fprintf(stderr, "err: failed to find class type info for %s\n", original_type_info->use_type_name);
                        return NULL;
                    }

                    // check if class field
                    operand_type_info = il_typeinfo_lookup_child(class_type_info, expression->left->operand);

                    // add the class name
                    if (operand_type_info != NULL) {
                        // add the class name to the type
                        sprintf_s(class_name, sizeof(class_name), "%s::", class_type_info->use_type_name);
                    }
                }

                // move the expression to the assignment variable
                expression = expression->left;
            }
            else {
                strcpy_s(class_name, sizeof(class_name), resolved_member_class_name);
            }
        }

        // lookup type information - locals first so scope shadowing wins
        if (operand_type_info == NULL) {
            operand_type_info = il_typeinfo_lookup(locals, expression->operand);
            if (operand_type_info == NULL) {
                operand_type_info = il_typeinfo_lookup(globals, expression->operand);
                if (operand_type_info != NULL) {
                    if (operand_type_info->def_type_name[0] != '\0' &&
                        strcmp(operand_type_info->def_type_name, "PALIL") == 0) {
                        strcpy_s(class_name, sizeof(class_name), "PALIL::");
                    }
                    else {
                        strcpy_s(class_name, sizeof(class_name), "Global::");
                    }
                }
                // fallback: check PAL static fields
                if (operand_type_info == NULL) {
                    operand_type_info = emit_il_lookup_pal_static_field(expression->operand, globals);
                    if (operand_type_info != NULL) {
                        strcpy_s(class_name, sizeof(class_name), "PALIL::");
                    }
                }
            }
        }

        if (operand_type_info == NULL) {
            fprintf(stderr, "err: failed to find type info for variable %s\n", expression->operand);
            return NULL;
        }

        // without a resolved member field are invalid— C does not support e.g.
        // `structVar += ...`.  This happens when the AST loses the member-access
        // info (e.g. `a->a += b.a` becomes `a += ...` by the time we get here).
        if (strcmp(operator, "=") != 0 &&
            operand_type_info != NULL &&
            (operand_type_info->attributes & il_typeinfo_attributes_class) != 0 &&
            class_name[0] == '\0') {
            fprintf(stderr, "err: compound assignment on whole class/struct variable %s is not supported in IL; member-access info may have been lost\n",
                expression->operand != NULL ? expression->operand : "<expr>");
            return NULL;
        }

        if (!((operand_type_info->attributes & il_typeinfo_attributes_array) != 0 &&
              expression->array_details != NULL &&
              expression->array_details->length > 0) &&
            can_model_string_pointer_operator == 0 &&
            type_is_store_compatible(operand_type_info, type_info) == 0) {
            if (((operand_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
                 is_char_buffer_array_type(type_info) != 0) ||
                (is_char_buffer_array_type(operand_type_info) != 0 &&
                 (type_info->attributes & il_typeinfo_attributes_string) != 0)) {
                fprintf(stderr, "err: aliasing char* storage with an inline char[] buffer is not stable in managed IL for %s; rewrite this to keep an explicit char[] plus index/length instead of relying on pointer or storage identity\n",
                    expression->operand != NULL ? expression->operand : "<expr>");
                return NULL;
            }
            fprintf(stderr, "err: storing %s in %s is not yet modeled correctly in IL for %s\n",
                type_info->use_type_name,
                operand_type_info->use_type_name,
                expression->operand != NULL ? expression->operand : "<expr>");
            return NULL;
        }

        if ((type_info->attributes & (il_typeinfo_attributes_array | il_typeinfo_attributes_class | il_typeinfo_attributes_string)) &&
            (expression->dereference_count != 0 || (operand_type_info->attributes & il_typeinfo_attributes_native_int)) &&
            (operand_type_info->attributes & il_typeinfo_attributes_byref) == 0) {
            fprintf(stderr, "err: storing managed references through pointer-style assignment is not verifiable in IL\n");
            return NULL;
        }

        if (operand_type_info->attributes & il_typeinfo_attributes_native_int &&
            expression->dereference_count == 0 &&
            type_info->kind != il_typeinfo_kind_builtin) {
            fprintf(stderr, "err: storing non-builtin values in native int %s is not verifiable in IL\n", expression->operand);
            return NULL;
        }

        // avoid the additional math if this is a direct assignment or adjustment
        if (operand_type_info->attributes & il_typeinfo_attributes_native_int && 
            expression->dereference_count == 0 &&
            type_info->kind == il_typeinfo_kind_builtin &&
            !(type_info->attributes & il_typeinfo_attributes_native_int)) {
            // this is a native int direct store (eg. address manipulation)
            // handle if this as a native int increment
            if (emit_il_native_int_size_mul(expression, operand_type_info, type_info) != 1) {
                fprintf(stderr, "err: failed to emit native int size mul for %s\n", expression->operand);
                return NULL;
            }
        }
    }

    {
        il_typeinfo* handled_type_info = NULL;
        int string_pointer_ret = emit_il_try_string_pointer_operator(
            operator,
            operator_left_type_info,
            operator_right_type_info,
            globals,
            &handled_type_info);

        if (string_pointer_ret < 0) {
            return NULL;
        }
        if (string_pointer_ret == 1) {
            type_info = handled_type_info;
            handled_string_pointer_operator = 1;
        }
    }

    // handle logical/numeric operators
    if (handled_string_pointer_operator == 0 &&
        emit_il_operator(operator) != 1) {
        fprintf(stderr, "err: operator %s is not yet supported in IL\n", operator);
        return NULL;
    }

    // handle store
    if (is_assignment(operator)) {
        // coerce object to specific managed reference type before storing
        // Skip coercion for array element stores — stelem.ref handles
        // runtime type checking against the element type, not the array type.
        if (!((operand_type_info->attributes & il_typeinfo_attributes_array) &&
              expression->array_details != NULL &&
              expression->array_details->length > 0)) {
            emit_il_coerce_object_to_managed(operand_type_info, type_info);
        }

        // check if the type on the stack is a function pointer
        if (type_info->attributes & il_typeinfo_attributes_delegate) {
            // this is a function pointer, so we need to store it as a delegate
            char delegate_type[128] = {0};
            strcpy_s(delegate_type, sizeof(delegate_type), operand_type_info->use_type_name);
            {
                int bi = 0;
                while (delegate_type[bi] != '\0') {
                    if (delegate_type[bi] == '[') { delegate_type[bi] = '\0'; break; }
                    bi++;
                }
            }
            {
                char ctor_sig[256];
                snprintf(ctor_sig, sizeof(ctor_sig), "instance void %s::.ctor(object, native int)", delegate_type);
                emit_op_newobj(&g_emit_ctx, ctor_sig);
            }
        }

        if (preserve_assignment_value != 0) {
            // Preserve the assignment-expression result across the store so C
            // constructs like `(a = 5, b = a)` keep the assigned value available.
            if (emit_il_assignment_temp_store(type_info) != 1) {
                fprintf(emit_output, "// failed to preserve the assignment value\n");
                return NULL;
            }
        }

        // widen int32 to int64 when the destination is a 64-bit numeric type
        // (placed after assignment-temp store so dup/box use the original width,
        // but before the actual variable store which needs the widened value)
        {
            int dest_is_64 = (operand_type_info->attributes & il_typeinfo_attributes_64bits) != 0;
            int value_is_64 = (type_info->attributes & il_typeinfo_attributes_64bits) != 0;
            int ref_mask = il_typeinfo_attributes_class | il_typeinfo_attributes_string |
                           il_typeinfo_attributes_delegate | il_typeinfo_attributes_array;
            if (dest_is_64 && !value_is_64 &&
                (type_info->attributes & ref_mask) == 0 &&
                (operand_type_info->attributes & ref_mask) == 0) {
                emit_il_conversion(operand_type_info->attributes);
            }
        }

        // convert char[] to string when storing into a string-typed destination
        if ((operand_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
            (type_info->attributes & il_typeinfo_attributes_array) != 0 &&
            (type_info->attributes & il_typeinfo_attributes_char) != 0) {
            emit_il_comment("convert char[] to string for assignment");
            emit_op_newobj(&g_emit_ctx, "instance void [mscorlib]System.String::.ctor(char[])");
        }

        // emit the store for the variable
        if (operand_type_info->attributes & il_typeinfo_attributes_native_int && expression->dereference_count == 0) {
            // this is a native int direct store (eg. address manipulation)

            // emit the variable store and not the indirect store
            if (emit_il_store(
                    assignment_target_name[0] != '\0' ? assignment_target_name : expression->operand, 
                    emit_il_load_store_modifier_none, 
                    operand_type_info, 
                    class_name) != 1) {
                fprintf(emit_output, "// failed to emit store for variable %s\n", expression->operand);
                return NULL;
            }
        }
        else {
            emit_il_load_store_modifier modifier = expression->modifier & expression_operand_modifier_dereference ? emit_il_load_store_modifier_dereference : emit_il_load_store_modifier_none;

            // check if this is an array store
            if (operand_type_info->attributes & il_typeinfo_attributes_array) {
                if (expression->array_details != NULL && expression->array_details->length > 0) {
                    // array index store
                    modifier |= emit_il_load_store_modifier_array_element;
                }
            }

            if (emit_il_store(
                    assignment_target_name[0] != '\0' ? assignment_target_name : expression->operand, 
                    modifier, 
                    operand_type_info, 
                    class_name) != 1) {
                fprintf(emit_output, "// failed to emit store for variable %s\n", expression->operand);
                return NULL;
            }
        }

        if (preserve_assignment_value != 0) {
            if (emit_il_assignment_temp_restore(type_info) != 1) {
                fprintf(emit_output, "// failed to restore the assignment value\n");
                return NULL;
            }
        }

    }

    return type_info;
}

il_typeinfo* emit_il_expression(
        expression_def* expression, 
        il_typeinfo* type_info, 
        il_typeinfo_collection* locals, 
        il_typeinfo_collection* globals,
        expression_extensions extra) {
    // emit the expression
    if (expression == NULL || type_info == NULL) {
        fprintf(emit_output, "    // no ld* for expression\n");
        return type_info;
    }

    // retain the original type_info (for certain cases of assignment)
    il_typeinfo* original_type_info = type_info;

    // check for common patterns that should 'hijack' the C representation and use an IL idiom
    int intrinsic_ret = emit_il_intrinsic(expression, type_info, locals, globals);
    if (intrinsic_ret < 0) {
        return NULL;
    }
    if (intrinsic_ret == 1) {
        // sizeof() emits ldc.i4 which is int32 on the stack, regardless of
        // the caller's expected type.  Return the actual stack type so that
        // call-site argument conversion logic can widen to uint64 when needed.
        if (expression->kind == expression_kind_function &&
            expression->operand != NULL &&
            strcmp(expression->operand, "sizeof") == 0) {
            il_typeinfo* sizeof_result_type = emit_il_get_or_register_type(globals, "int32", "int32");
            if (sizeof_result_type != NULL) return sizeof_result_type;
        }
        // intrinsic applied, continue
        return type_info;
    }

    if (expression->kind == expression_kind_operator &&
        expression->operator != NULL &&
        expression->left != NULL &&
        expression->right != NULL &&
        (strcmp(expression->operator, "&&") == 0 || strcmp(expression->operator, "||") == 0)) {
        char label_short_circuit_true[64] = { 0 };
        char label_short_circuit_false[64] = { 0 };
        char label_short_circuit_end[64] = { 0 };
        il_typeinfo* logical_type_info = emit_il_get_or_register_type(globals, "int32", "int32");

        if (logical_type_info == NULL) {
            fprintf(stderr, "err: failed to get int32 type info for logical operator %s\n", expression->operator);
            return NULL;
        }

        sprintf_s(label_short_circuit_true, sizeof(label_short_circuit_true), "logical_true_%d", emit_il_label_counter++);
        sprintf_s(label_short_circuit_false, sizeof(label_short_circuit_false), "logical_false_%d", emit_il_label_counter++);
        sprintf_s(label_short_circuit_end, sizeof(label_short_circuit_end), "logical_end_%d", emit_il_label_counter++);

        if (strcmp(expression->operator, "&&") == 0) {
            emit_il_comment("evaluate logical-and left operand");
            if (emit_il_expression(expression->left, logical_type_info, locals, globals, extra) == NULL) {
                fprintf(stderr, "err: failed to emit left operand for logical and\n");
                return NULL;
            }
            emit_op_brfalse(&g_emit_ctx, label_short_circuit_false);

            emit_il_comment("evaluate logical-and right operand");
            if (emit_il_expression(expression->right, logical_type_info, locals, globals, extra) == NULL) {
                fprintf(stderr, "err: failed to emit right operand for logical and\n");
                return NULL;
            }
            emit_op_brfalse(&g_emit_ctx, label_short_circuit_false);

            emit_op_br(&g_emit_ctx, label_short_circuit_true);
            fprintf(emit_output, "    %s:\n", label_short_circuit_false);
            emit_op_ldc_i4(&g_emit_ctx, 0);
            emit_op_br(&g_emit_ctx, label_short_circuit_end);
            fprintf(emit_output, "    %s:\n", label_short_circuit_true);
            emit_op_ldc_i4(&g_emit_ctx, 1);
            fprintf(emit_output, "    %s:\n", label_short_circuit_end);
        }
        else {
            emit_il_comment("evaluate logical-or left operand");
            if (emit_il_expression(expression->left, logical_type_info, locals, globals, extra) == NULL) {
                fprintf(stderr, "err: failed to emit left operand for logical or\n");
                return NULL;
            }
            emit_op_brtrue(&g_emit_ctx, label_short_circuit_true);

            emit_il_comment("evaluate logical-or right operand");
            if (emit_il_expression(expression->right, logical_type_info, locals, globals, extra) == NULL) {
                fprintf(stderr, "err: failed to emit right operand for logical or\n");
                return NULL;
            }
            emit_op_brtrue(&g_emit_ctx, label_short_circuit_true);

            fprintf(emit_output, "    %s:\n", label_short_circuit_false);
            emit_op_ldc_i4(&g_emit_ctx, 0);
            emit_op_br(&g_emit_ctx, label_short_circuit_end);
            fprintf(emit_output, "    %s:\n", label_short_circuit_true);
            emit_op_ldc_i4(&g_emit_ctx, 1);
            fprintf(emit_output, "    %s:\n", label_short_circuit_end);
        }

        return logical_type_info;
    }

    // handle early-return expression kinds
    if (expression->kind == expression_kind_array_initialization) {
        return emit_il_expr_array_init(expression, type_info, locals, globals);
    }
    if (expression->kind == expression_kind_compound_expression) {
        return emit_il_expr_compound(expression, type_info, locals, globals, extra);
    }

    // handle expressions recursively
    int arithmetic_promote_to_real = 0;
    il_typeinfo_attributes arithmetic_real_attributes = il_typeinfo_attributes_none;
    il_typeinfo* left_emitted_type_info = NULL;
    expression_extensions propagated_extra = extra;
    if (expression->left != NULL) {
        int should_emit_left_expression = 1;
        expression_def* left_expression_to_emit = expression->left;
        expression_extensions left_extra = propagated_extra;
        if (expression->operator != NULL) {
            if (strcmp(expression->operator, "=") == 0) {
                left_extra |= expression_extension_simple_assignment;
            }
            if (is_assignment(expression->operator)) {
                left_extra |= expression_extension_assignment;
            }
            // The left side of a member access (-> or .) is the owner object,
            // not the assignment target.  Strip inherited assignment flags so
            // byref owners get a full dereference instead of the suppressed
            // load that the assignment path uses.
            if (strcmp(expression->operator, "->") == 0 ||
                strcmp(expression->operator, ".") == 0) {
                left_extra &= ~(expression_extension_simple_assignment |
                                expression_extension_assignment);
            }
        }

        if (should_emit_left_expression != 0) {
            // emit the left expression
            left_emitted_type_info = emit_il_expression(left_expression_to_emit, type_info, locals, globals, left_extra);
            if (left_emitted_type_info == NULL) {
                fprintf(emit_output, "// failed to emit left expression\n");
                return NULL;
            }

            // update the type info
            type_info = left_emitted_type_info;
        }

        if (expression->operator != NULL &&
            (strcmp(expression->operator, "+") == 0 ||
             strcmp(expression->operator, "-") == 0 ||
             strcmp(expression->operator, "*") == 0 ||
             strcmp(expression->operator, "/") == 0 ||
             strcmp(expression->operator, "%") == 0)) {
            il_typeinfo* right_hint_type_info = expression->right != NULL ? lookup_type_info_by_expression(expression->right, locals, globals) : NULL;
            int promote_width_64 = 0;

            if ((left_emitted_type_info != NULL && (left_emitted_type_info->attributes & il_typeinfo_attributes_real) != 0) ||
                (right_hint_type_info != NULL && (right_hint_type_info->attributes & il_typeinfo_attributes_real) != 0) ||
                (original_type_info != NULL && (original_type_info->attributes & il_typeinfo_attributes_real) != 0)) {
                arithmetic_promote_to_real = 1;
                if ((left_emitted_type_info != NULL && (left_emitted_type_info->attributes & il_typeinfo_attributes_64bits) != 0) ||
                    (right_hint_type_info != NULL && (right_hint_type_info->attributes & il_typeinfo_attributes_64bits) != 0) ||
                    (original_type_info != NULL && (original_type_info->attributes & il_typeinfo_attributes_64bits) != 0)) {
                    promote_width_64 = 1;
                }

                arithmetic_real_attributes = il_typeinfo_attributes_real |
                    (promote_width_64 != 0 ? il_typeinfo_attributes_64bits : il_typeinfo_attributes_32bits);

                if ((left_emitted_type_info->attributes & il_typeinfo_attributes_real) == 0) {
                    emit_il_conversion(arithmetic_real_attributes);
                }
            }
        }
    }

    // main expression
    il_typeinfo* operand_type_info = NULL;
    expression_def* array_index = NULL;
    char param_types[256] = {0};
    char class_name[128] = {0};
    char implicit_assignment_class_name[128] = {0};
    char implicit_assignment_target_name[128] = {0};
    int is_simple_assignment_operator = 0;
    int is_assignment_operator = 0;
    int continue_member_chain = 0;
    il_typeinfo* implicit_assignment_target_type_info = NULL;
    switch(expression->kind) {
    case expression_kind_constant_number:
    case expression_kind_constant_string:
    case expression_kind_constant_character:
        {
        il_typeinfo* const_result = emit_il_expr_constant(expression, type_info, globals, extra);
        if (const_result == NULL) return NULL;
        type_info = const_result;
        }
        break;

    case expression_kind_variable:
        {
        emit_il_var_early_return = 0;
        emit_il_expr_variable(expression, type_info, locals, globals, extra, class_name);
        if (emit_il_var_result == NULL) return NULL;
        type_info = emit_il_var_result;
        is_simple_assignment_operator = emit_il_var_is_simple_assignment;
        is_assignment_operator = emit_il_var_is_assignment;
        continue_member_chain = emit_il_var_continue_member_chain;
        implicit_assignment_target_type_info = emit_il_var_implicit_target_type;
        strcpy_s(implicit_assignment_class_name, sizeof(implicit_assignment_class_name), emit_il_var_implicit_class_name);
        strcpy_s(implicit_assignment_target_name, sizeof(implicit_assignment_target_name), emit_il_var_implicit_target_name);
        strcpy_s(class_name, sizeof(class_name), emit_il_var_class_name);
        if (emit_il_var_early_return) return type_info;
        }
        break;
    
    case expression_kind_macro:
    case expression_kind_function:
        {
        emit_il_fn_call_member_chain = 0;
        il_typeinfo* fn_result = emit_il_expr_function_call(expression, type_info, locals, globals, extra, class_name);
        if (fn_result == NULL) return NULL;
        type_info = fn_result;
        continue_member_chain = emit_il_fn_call_member_chain;
        }
        break;

    case expression_kind_operator:
        if (expression->operator == NULL) {
            fprintf(stderr, "err: operator is NULL\n");
            return NULL;
        }
        
        // handle instance methods on classes
        if (strcmp(expression->operator, "->") == 0 || strcmp(expression->operator, ".") == 0) {
            expression_def* member_expression = expression;
            il_typeinfo* member_owner_type_info = NULL;

            if (member_expression->left != NULL) {
                member_owner_type_info = lookup_type_info_by_expression(member_expression->left, locals, globals);
            }

            // the left/base object has already been emitted in the recursive walk above
            expression = member_expression->right; // this is the variable or operator

            // Resolve the owning/base type for the member access. The recursive emit
            // below expects the containing object type so it can resolve the leaf field.
            if (member_owner_type_info != NULL) {
                type_info = member_owner_type_info;
            }
            else if (type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for expression %s\n", expression->operand);
                return NULL;
            }

            // emit the operand expression
            // Propagate assignment flags so the leaf field in the chain skips its load
            // for simple assignments (e.g. (*ptr)->field->leaf = value).
            operand_type_info = emit_il_expression(expression, type_info, locals, globals,
                expression_extension_member_access | (extra & (expression_extension_simple_assignment | expression_extension_assignment)));
            if (operand_type_info == NULL) {
                fprintf(stderr, "err: failed to emit expression for variable %s\n", expression->operand);
                return NULL;
            }
            // update the type info
            type_info = operand_type_info;

            // The recursive emit_il_expression call above already walked the
            // entire member-access chain (e.g. variable->name).  Advance
            // `expression` to the rightmost leaf so the generic right-side
            // continuation below does not double-process inner nodes.
            while (expression->right != NULL &&
                   expression->operator != NULL &&
                   (strcmp(expression->operator, "->") == 0 || strcmp(expression->operator, ".") == 0)) {
                expression = expression->right;
            }
        }
        break;

    case expression_kind_cast:
        // handled below (after resolving right)
        break;

    default:
        fprintf(emit_output, "// unsupported expression ld* %d\n", expression->kind);
        return NULL;
    }

    //
    // type_info represents what is on top of the virtual stack 
    // (if necessary) class_name holds the class name of this type
    //
  
    // emit modifiers
    if (emit_il_for_modifer(expression, type_info, class_name) != 1) {
        fprintf(stderr, "err: failed to emit prefix modifier for variable %s\n", expression->operand);
        return NULL;
    }

    // detect and start the setup for ternary operators
    int is_ternary = 0;
    expression_def* parent_expression = expression;
    // For compound assignments (|=, +=, etc.) with a ternary right side,
    // skip this optimization — it would apply the compound operator BEFORE
    // the ternary branches, producing (a op cond) ? true : false instead
    // of a op= (cond ? true : false).  Simple = is fine because
    // emit_il_operator("=") emits nothing.
    // Also skip for non-assignment binary operators (-, +, *, etc.) since
    // emitting the operator before the ternary condition corrupts the stack.
    int is_simple_assignment = (expression->operator != NULL &&
                                strcmp(expression->operator, "=") == 0);
    if (expression->kind != expression_kind_cast &&
        is_simple_assignment &&
        expression->right != NULL && 
        expression->right->kind == expression_kind_operator &&
        expression->right->operator != NULL &&
        strcmp(expression->right->operator, "?") == 0) {
        // emit the remainder of the expression (if applicable)
        if (expression->right->left != NULL) {
            operand_type_info = emit_il_expression(expression->right->left, type_info, locals, globals, expression_extension_none);
            if (operand_type_info == NULL) {
                fprintf(stderr, "err: failed to emit left expression\n");
                return NULL;
            }
            // update type info
            type_info = operand_type_info;
        }

        // emit the operator
        if (emit_il_operator(expression->operator) != 1) {
            fprintf(stderr, "err: failed to emit operator %s\n", expression->operator);
            return NULL;
        }

        // now the remainder is the equivalent to an if block
        expression = expression->right;
        if (expression->right == NULL) {
            fprintf(stderr, "err: expected right expression for ternary operator\n");
            return NULL;
        }
        expression = expression->right;

        // indicate that the remainder of the ternary should be emitted
        is_ternary = 1;
    }
    else if (expression != NULL && 
        expression->kind == expression_kind_operator &&
        expression->operator != NULL &&
        strcmp(expression->operator, "?") == 0) {
        // adjust the expression to the right portion
        expression = expression->right;

        // indicate that the remainder of the ternary should be emitted
        is_ternary = 1;
    }

    // emit the remainder of the ternary
    if (is_ternary == 1) {
        // sanity check
        if (expression == NULL || 
            expression->kind != expression_kind_operator ||
            expression->operator == NULL ||     
            strcmp(expression->operator, ":") != 0) {
            fprintf(stderr, "err: invalid ternary operator\n");
            return NULL;
        }

        // branch if false
        char label_false[32];
        char label_end[32];
        sprintf_s(label_false, sizeof(label_false), "if_false_%d", emit_il_label_counter++);
        emit_il_comment("branch to the false arm when the ternary condition is false");
        emit_op_brfalse(&g_emit_ctx, label_false);

        // left is true
        emit_il_comment("evaluate the true arm of the ternary");
        operand_type_info = emit_il_expression(expression->left, type_info, locals, globals, expression_extension_none);
        if (operand_type_info == NULL) {
            fprintf(stderr, "err: failed to emit true expression\n");
            return NULL;
        }
        
        // branch to the end
        sprintf_s(label_end, sizeof(label_end), "if_end_%d", emit_il_label_counter++);
        emit_il_comment("skip the false arm after the true result is computed");
        emit_op_br(&g_emit_ctx, label_end);

        // right is false
        fprintf(emit_output, "    %s:\n", label_false); // this is the label for the false block

        // emit the false body
        emit_il_comment("evaluate the false arm of the ternary");
        type_info = emit_il_expression(expression->right, operand_type_info, locals, globals, expression_extension_none);
        if (type_info == NULL) {
            fprintf(stderr, "err: failed to emit false expression\n");
            return NULL;
        }

        // Reconcile type mismatch at ternary merge: char[] vs string.
        // In C, char[] (fixed buffer) and char* (string) are interchangeable,
        // but in IL they're distinct reference types.  Insert char_buffer_to_string
        // conversion in the branch that produces char[].
        {
            int true_is_char_array = (operand_type_info->attributes & il_typeinfo_attributes_array) != 0 &&
                                     (operand_type_info->attributes & il_typeinfo_attributes_char) != 0;
            int false_is_char_array = (type_info->attributes & il_typeinfo_attributes_array) != 0 &&
                                      (type_info->attributes & il_typeinfo_attributes_char) != 0;
            int true_is_string = (operand_type_info->attributes & il_typeinfo_attributes_string) != 0;
            int false_is_string = (type_info->attributes & il_typeinfo_attributes_string) != 0;

            if (true_is_char_array && false_is_string) {
                // True arm (char[]) already emitted with br to label_end.
                // Convert false arm: nothing needed (already string).
                // Redirect true arm's br target through a trampoline that converts char[] → string.
                char label_merge[32];
                sprintf_s(label_merge, sizeof(label_merge), "if_end_%d", emit_il_label_counter++);
                emit_op_br(&g_emit_ctx, label_merge);
                fprintf(emit_output, "    %s:\n", label_end);
                emit_op_call(&g_emit_ctx, "string PALIL::char_buffer_to_string(char[])");
                sprintf_s(label_end, sizeof(label_end), "%s", label_merge);
                type_info = emit_il_get_or_register_type(globals, "string", "string");
                operand_type_info = type_info;
            }
            else if (false_is_char_array && true_is_string) {
                // False arm (char[]) is on stack now — convert it before the merge label.
                emit_op_call(&g_emit_ctx, "string PALIL::char_buffer_to_string(char[])");
                type_info = emit_il_get_or_register_type(globals, "string", "string");
                operand_type_info = type_info;
            }
        }

        // add label of the end
        fprintf(emit_output, "    %s:\n", label_end); // this is the label for the end of the if block

        // emit store
        if (parent_expression->operator != NULL && is_assignment(parent_expression->operator)) {
            // use the assignment target's type_info (set during variable processing)
            // rather than the ternary result type which may be a builtin
            il_typeinfo* store_type = implicit_assignment_target_type_info != NULL ? implicit_assignment_target_type_info : type_info;
            char* store_class = implicit_assignment_class_name[0] != '\0' ? implicit_assignment_class_name : class_name;
            int preserve_assignment_value = assignment_preserves_value(parent_expression);

            if (preserve_assignment_value != 0) {
                // Ternary-backed assignments still need the assigned value to remain
                // available as the expression result so surrounding C expressions and
                // expression-statements see the same value semantics as non-ternary assignments.
                if (emit_il_assignment_temp_store(type_info) != 1) {
                    fprintf(emit_output, "// failed to preserve the ternary assignment value\n");
                    return NULL;
                }
            }

            // handle assignment — detect array element store for ternary-backed assignments
            {
                emit_il_load_store_modifier ternary_store_modifier = emit_il_load_store_modifier_none;
                if ((store_type->attributes & il_typeinfo_attributes_array) &&
                    parent_expression->array_details != NULL &&
                    parent_expression->array_details->length > 0) {
                    ternary_store_modifier |= emit_il_load_store_modifier_array_element;
                }
                if (emit_il_store(
                        parent_expression->operand, 
                        ternary_store_modifier, 
                        store_type, 
                        store_class) != 1) {
                    fprintf(emit_output, "// failed to emit store for variable %s\n", parent_expression->operand);
                    return NULL;
                }
            }

            if (preserve_assignment_value != 0) {
                if (emit_il_assignment_temp_restore(type_info) != 1) {
                    fprintf(emit_output, "// failed to restore the ternary assignment value\n");
                    return NULL;
                }
            }
        }

        return type_info;
    }

    // Snapshot the stack type after the left operand has been fully emitted and
    // the switch case has resolved any member-access chains.  This is the actual
    // CLR-verifiable type sitting on top of the evaluation stack for the left side
    // of any subsequent operator.  We prefer this over an expression-tree lookup
    // because nested operator nodes (e.g. || inside >) can cause the tree-walk to
    // resolve a completely different type.
    il_typeinfo* left_stack_type_info = type_info;

    // continue to walk the expression tree
    if (expression->right != NULL) {
        if ((expression->kind & expression_kind_cast) != 0 &&
            expression->right->kind == expression_kind_array_initialization) {
            // Compound literals are lowered as one unit in the cast-handling path below.
            // Emitting the synthetic initializer subtree here would corrupt the evaluation stack.
        }
        else if (expression->operator != NULL && strcmp(expression->operator, ",") == 0) {
            if (expression_statement_needs_pop(expression->left, left_emitted_type_info) == 1) {
                emit_il_comment("discard the left side of the comma operator and keep the right result");
                emit_op_pop(&g_emit_ctx);
            }

            operand_type_info = emit_il_expression(expression->right, original_type_info, locals, globals, expression_extension_none);
            if (operand_type_info == NULL) {
                fprintf(emit_output, "// failed to emit right expression\n");
                return NULL;
            }
            return operand_type_info;
        }
        else {
            // emit the right expression
            expression_extensions right_extra = expression_extension_none;
            il_typeinfo* left_type_info = type_info;
            if (continue_member_chain != 0) {
                right_extra = propagated_extra;
                right_extra |= expression_extension_member_access;
                if (expression->operator != NULL &&
                    is_assignment(expression->operator)) {
                    right_extra |= expression_extension_assignment;
                    if (strcmp(expression->operator, "=") == 0) {
                        right_extra |= expression_extension_simple_assignment;
                    }
                }
            }

            operand_type_info = emit_il_expression(expression->right, type_info, locals, globals, right_extra);
            if (operand_type_info == NULL) {
                fprintf(emit_output, "// failed to emit right expression\n");
                return NULL;
            }
            // update type info
            type_info = operand_type_info;

            // Binary operators (clt, ceq, add, sub, …) require both operands to
            // share the same CIL numeric type.  When the left operand is wider than
            // the right (e.g. Long vs Int32 from strlen mixed with int), widen the
            // right to match.  Only applies to integer types — float promotion is
            // handled separately by arithmetic_promote_to_real.
            // Skip simple '=' assignments (no arithmetic); compound assignments
            // like '+=' still need the operands to match for the arithmetic op.
            if (expression->operator != NULL &&
                strcmp(expression->operator, "=") != 0 &&
                left_type_info != NULL && operand_type_info != NULL) {
                const il_typeinfo_attributes int_width_mask =
                    il_typeinfo_attributes_8bits |
                    il_typeinfo_attributes_16bits |
                    il_typeinfo_attributes_32bits |
                    il_typeinfo_attributes_64bits |
                    il_typeinfo_attributes_unsigned;

                int left_is_int = (left_type_info->attributes & (il_typeinfo_attributes_32bits | il_typeinfo_attributes_64bits | il_typeinfo_attributes_16bits | il_typeinfo_attributes_8bits)) != 0 &&
                                  (left_type_info->attributes & il_typeinfo_attributes_real) == 0;
                int right_is_int = (operand_type_info->attributes & (il_typeinfo_attributes_32bits | il_typeinfo_attributes_64bits | il_typeinfo_attributes_16bits | il_typeinfo_attributes_8bits)) != 0 &&
                                   (operand_type_info->attributes & il_typeinfo_attributes_real) == 0;

                if (left_is_int && right_is_int &&
                    (left_type_info->attributes & int_width_mask) != (operand_type_info->attributes & int_width_mask)) {
                    emit_il_conversion(left_type_info->attributes);
                    type_info = left_type_info;
                }
            }

            if (arithmetic_promote_to_real == 1 &&
                (operand_type_info->attributes & il_typeinfo_attributes_real) == 0) {
                emit_il_conversion(arithmetic_real_attributes);
            }

            if (expression->operator == NULL &&
                expression->kind == expression_kind_constant_string &&
                left_type_info != NULL &&
                operand_type_info != NULL &&
                (left_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
                (operand_type_info->attributes & il_typeinfo_attributes_string) != 0) {
                emit_il_comment("concatenate adjacent string literals");
                emit_op_call(&g_emit_ctx, "string [mscorlib]System.String::Concat(string, string)");
                type_info = left_type_info;
            }
        }
    }

    // handle casts
    if (expression->kind & expression_kind_cast) {
        if (expression->right != NULL &&
            expression->right->kind == expression_kind_array_initialization) {
            il_typeinfo* compound_type_info = emit_il_compound_literal(expression, locals, globals);
            if (compound_type_info == NULL) {
                return NULL;
            }
            type_info = compound_type_info;
        }
        else {
            // lookup this type
            il_typeinfo* cast_type_info = il_typeinfo_lookup(globals, expression->operand);
            if (cast_type_info == NULL) {
                // generate the type info based on the name
                cast_type_info = il_typeinfo_parse_il_typeinfo(NULL, expression->operand);
                if (cast_type_info == NULL) {
                    fprintf(stderr, "err: failed to generate type info for cast type %s\n", expression->operand);
                    return NULL;
                }

                // add to the global types
                il_typeinfo_collection_add(globals, cast_type_info);
            }

            // emit the appropriate conversion for this type_info
            emit_il_comment("cast the current value to %s", expression->operand);
            if (strcmp(expression->operand, "void") == 0) {
                // (void)expr discards the expression result
                emit_op_pop(&g_emit_ctx);
            }
            else if ((cast_type_info->attributes & (il_typeinfo_attributes_class |
                                               il_typeinfo_attributes_delegate |
                                               il_typeinfo_attributes_string |
                                               il_typeinfo_attributes_array)) != 0) {
                if ((cast_type_info->attributes & il_typeinfo_attributes_string) != 0) {
                    // if the source is char[], convert via String constructor instead of castclass
                    if (type_info != NULL &&
                        (type_info->attributes & il_typeinfo_attributes_array) != 0 &&
                        (type_info->attributes & il_typeinfo_attributes_char) != 0) {
                        emit_op_newobj(&g_emit_ctx, "instance void [mscorlib]System.String::.ctor(char[])");
                    }
                    else {
                        emit_op_castclass(&g_emit_ctx, "[mscorlib]System.String");
                    }
                }
                else {
                    emit_op_castclass(&g_emit_ctx, cast_type_info->use_type_name);
                }
            }
            else if ((type_info != NULL) &&
                     (type_info->attributes & il_typeinfo_attributes_class) != 0 &&
                     (cast_type_info->attributes & il_typeinfo_attributes_native_int) != 0) {
                fprintf(stderr, "err: cannot cast managed reference to native int\n");
                return NULL;
            }
            else if (emit_il_conversion(cast_type_info->attributes) != 1) {
                fprintf(stderr, "err: nyi cast for %s\n", expression->operand);
                return NULL;
            }

            // set the type info
            type_info = cast_type_info;
        }
    }

    // check if operator
    if (expression->operator != NULL) {
        il_typeinfo* op_result = emit_il_expr_operator_and_assignment(
            expression, type_info, original_type_info, left_stack_type_info,
            class_name, locals, globals);
        if (op_result == NULL) return NULL;
        type_info = op_result;
    }

    // pass along the type info for the top of the virtual stack
    return type_info;
}

int emit_il_variable(
    variable_def* variable, 
    emit_il_variable_kind kind,
    il_typeinfo_collection* locals, 
    il_typeinfo_collection* globals) {
    // emit the expression for the variable
    if (variable == NULL) {
        fprintf(emit_output, "    // invalid variable which is null\n");
        return 1;
    }

    if (variable->name == NULL &&
        (variable->type_name == NULL || variable->type_name[0] == '\0') &&
        variable->initialization_expression != NULL) {
        il_typeinfo* expression_type_info = lookup_type_info_by_expression(variable->initialization_expression, locals, globals);
        if (expression_type_info == NULL) {
            fprintf(stderr, "err: failed to find type info for expression-style loop initializer\n");
            return 0;
        }

        emit_il_comment("evaluate expression-style initializer");
        expression_type_info = emit_il_expression(variable->initialization_expression, expression_type_info, locals, globals, expression_extension_none);
        if (expression_type_info == NULL) {
            fprintf(stderr, "err: failed to emit expression-style loop initializer\n");
            return 0;
        }

        if (expression_statement_needs_pop(variable->initialization_expression, expression_type_info) == 1) {
            emit_il_comment("discard the unused result of the expression-style initializer");
            emit_op_pop(&g_emit_ctx);
        }

        return 1;
    }

    // check if the variable has an initialization expression
    if (variable->array_sizes != NULL && variable->array_sizes->length > 0) {
        // array initialization is different
    } else if (variable->initialization_expression == NULL) {
        // Some C storage-backed locals/globals (notably struct values) still need a managed
        // instance allocated even when there is no explicit initializer.
    }

    // get type info for this variable
    char class_name[128] = {0};
    il_typeinfo* type_info = il_typeinfo_lookup(locals, variable->name);
    if (type_info == NULL) {
        type_info = il_typeinfo_lookup(globals, variable->name);
        if (type_info != NULL) {
            // add the default Global class name to the type
            strcpy_s(class_name, sizeof(class_name), "Global::");
        }
    }
    if (type_info == NULL) {
        fprintf(stderr, "err: failed to find type info for variable %s\n", variable->name);
        return 0;
    }

    // check if already initialized
    // When the variable has an explicit initializer or is an array, always
    // re-emit because C allows same-named variables in nested scopes
    // (for-body, if-body, etc.) that all collapse to one IL local.  Skipping
    // re-initialization would cause stale values from a prior scope to be
    // observed, or (for arrays) leave the local null when only one branch
    // allocates the buffer.
    if (type_info->is_initialization_emitted) {
        if (variable->initialization_expression != NULL ||
            (variable->array_sizes != NULL && variable->array_sizes->length > 0)) {
            type_info->is_initialization_emitted = 0;
        }
        else {
            return 1;
        }
    }

    if ((variable->array_sizes == NULL || variable->array_sizes->length == 0) &&
        variable->initialization_expression == NULL) {
        if ((type_info->attributes & il_typeinfo_attributes_class) != 0 &&
            (type_info->attributes & (il_typeinfo_attributes_string |
                                      il_typeinfo_attributes_delegate)) == 0) {
            il_typeinfo* storage_type_info = type_info;
            char storage_type_name[128] = { 0 };

            if (storage_type_info->children == NULL || storage_type_info->children->length == 0) {
                slice_type_name_only(storage_type_info->use_type_name, storage_type_name, sizeof(storage_type_name));
                if (storage_type_name[0] == '\0' &&
                    storage_type_info->owner_name[0] != '\0') {
                    strcpy_s(storage_type_name, sizeof(storage_type_name), storage_type_info->owner_name);
                }

                il_typeinfo* resolved_storage_type = il_typeinfo_lookup(
                    globals,
                    storage_type_name[0] != '\0' ? storage_type_name : storage_type_info->use_type_name);
                if (resolved_storage_type != NULL) {
                    storage_type_info = resolved_storage_type;
                }
            }

            if (storage_type_info->children != NULL && storage_type_info->children->length > 0) {
                emit_il_comment("allocate default instance storage for %s", variable->name);
                {
                    char ctor_sig[256];
                    snprintf(ctor_sig, sizeof(ctor_sig), "instance void %s::.ctor()", storage_type_info->use_type_name);
                    emit_op_newobj(&g_emit_ctx, ctor_sig);
                }
                type_info->is_initialization_emitted = 1;

                if (kind == emit_il_variable_kind_load_only) {
                    return 1;
                }

                if (emit_il_store(
                        variable->name,
                        emit_il_load_store_modifier_none,
                        type_info,
                        class_name) != 1) {
                    fprintf(stderr, "err: failed to emit default-instance store for variable %s\n", variable->name);
                    return 0;
                }

                return 1;
            }
        }

        fprintf(emit_output, "    // no initialization expression for variable %s\n", variable->name);
        type_info->is_initialization_emitted = 1;
        return 1;
    }

    if (type_info->attributes & il_typeinfo_attributes_union) {
        fprintf(stderr, "err: union initialization is not yet supported in IL for variable %s\n", variable->name);
        return 0;
    }

    emit_il_comment("begin initialization for %s", variable->name);

    // initialization
    if (variable->array_sizes != NULL && variable->array_sizes->length > 0) {
        if (emit_il_array_has_explicit_or_inferable_size(variable) == 0) {
            emit_il_comment("leave %s uninitialized because its array bound is incomplete", variable->name);
            type_info->is_initialization_emitted = 1;
            return 1;
        }

        // this is an array, emit the array initialization
        emit_il_comment("allocate and initialize array storage for %s", variable->name);
        if (emit_il_array_initialize(
                variable, 
                type_info, 
                class_name, 
                (kind == emit_il_variable_kind_global) ? array_init_location_static_field : array_init_location_local,
                locals,
                globals
            ) != 1) {
            fprintf(stderr, "err: failed to emit array initialization for variable %s\n", variable->name);
            return 0;
        }

        // array initialization does not need a trailing store, so change the type to load only
        kind = emit_il_variable_kind_load_only;

        if (variable->initialization_expression != NULL &&
            variable->initialization_expression->kind != expression_kind_array_initialization) {
            fprintf(stderr, "err: array copy or pointer-style initialization for %s is not verifiable in IL\n", variable->name);
            return 0;
        }
    }

    // initialize
    if (variable->initialization_expression != NULL) {
        emit_il_comment("evaluate initializer for %s", variable->name);
        il_typeinfo* expression_type_info = emit_il_expression(variable->initialization_expression, type_info, locals, globals, expression_extension_none);
        if (expression_type_info == NULL) {
            fprintf(stderr, "err: failed to emit expression for variable %s\n", variable->name);
            return 0;
        }

        if ((type_info->attributes & il_typeinfo_attributes_native_int) &&
            (expression_type_info->attributes & (il_typeinfo_attributes_array | il_typeinfo_attributes_class | il_typeinfo_attributes_string))) {
            fprintf(stderr, "err: managed reference initialization for %s is not verifiable in IL\n", variable->name);
            return 0;
        }

        emit_il_coerce_object_to_managed(type_info, expression_type_info);

        // convert char[] to string when initializing a string-typed variable
        if ((type_info->attributes & il_typeinfo_attributes_string) != 0 &&
            (expression_type_info->attributes & il_typeinfo_attributes_array) != 0 &&
            (expression_type_info->attributes & il_typeinfo_attributes_char) != 0) {
            emit_il_comment("convert char[] to string for initialization");
            emit_op_newobj(&g_emit_ctx, "instance void [mscorlib]System.String::.ctor(char[])");
        }

        // widen int32 to int64 for initialization of 64-bit variables
        {
            int dest_is_64 = (type_info->attributes & il_typeinfo_attributes_64bits) != 0;
            int value_is_64 = (expression_type_info->attributes & il_typeinfo_attributes_64bits) != 0;
            int ref_mask = il_typeinfo_attributes_class | il_typeinfo_attributes_string |
                           il_typeinfo_attributes_delegate | il_typeinfo_attributes_array;
            if (dest_is_64 && !value_is_64 &&
                (expression_type_info->attributes & ref_mask) == 0 &&
                (type_info->attributes & ref_mask) == 0) {
                emit_il_conversion(type_info->attributes);
            }
        }
    }

    // mark as initialized
    type_info->is_initialization_emitted = 1;

    // exit early if load only
    if (kind == emit_il_variable_kind_load_only) return 1;

    // store
    if (emit_il_store(
            variable->name, 
            emit_il_load_store_modifier_none, 
            type_info, 
            class_name) != 1) {
        fprintf(stderr, "err: failed to emit store for variable %s\n", variable->name);
        return 0;
    }

    return 1;
}

il_typeinfo* lookup_type_info_by_expression(
                    expression_def* expr, 
                    il_typeinfo_collection* local, 
                    il_typeinfo_collection* globals) {
    if (expr == NULL) return NULL;

    // trying looking up local
    il_typeinfo* local_type_info = il_typeinfo_lookup_by_expression(local, expr);
    if (local_type_info != NULL) {
        return local_type_info;
    }

    // trying looking up global
    il_typeinfo* global_type_info = il_typeinfo_lookup_by_expression(globals, expr);
    if (global_type_info != NULL) {
        return global_type_info;
    }

    if (expr->kind == expression_kind_variable &&
        expr->operand != NULL) {
        il_typeinfo* field_type_info = emit_il_lookup_unique_field_type(local, expr->operand);
        if (field_type_info == NULL) {
            field_type_info = emit_il_lookup_unique_field_type(globals, expr->operand);
        }
        if (field_type_info != NULL) {
            return field_type_info;
        }
    }

    if (expr->kind == expression_kind_constant_string) {
        return emit_il_get_or_register_type(globals, "string", "char*");
    }

    if (expr->kind == expression_kind_constant_character) {
        return emit_il_get_or_register_type(globals, "char", "char");
    }

    if (expr->kind == expression_kind_constant_number) {
        if (expr->operand != NULL && strchr(expr->operand, '.') != NULL) {
            return emit_il_get_or_register_type(globals, "float64", "double");
        }

        return emit_il_get_or_register_type(globals, "int32", "int32");
    }

    if (expr->kind == expression_kind_variable &&
        expr->operand != NULL &&
        strcmp(expr->operand, "NULL") == 0) {
        return emit_il_get_or_register_type(globals, "object", "void*");
    }

    if (expr->kind == expression_kind_variable &&
        expr->operand != NULL &&
        (strcmp(expr->operand, "INT_MAX") == 0 ||
         strcmp(expr->operand, "INT_MIN") == 0)) {
        return emit_il_get_or_register_type(globals, "int32", "int32");
    }

    if ((expr->kind == expression_kind_function || expr->kind == expression_kind_macro) &&
        expr->operand != NULL) {
        il_typeinfo* function_type_info = il_typeinfo_lookup(local, expr->operand);
        if (function_type_info == NULL) {
            function_type_info = il_typeinfo_lookup(globals, expr->operand);
        }
        if (function_type_info != NULL) {
            il_typeinfo* return_type_info = il_typeinfo_lookup(globals, function_type_info->use_type_name);
            return return_type_info != NULL ? return_type_info : function_type_info;
        }

        if (strcmp(expr->operand, "NULL") == 0) {
            return emit_il_get_or_register_type(globals, "object", "void*");
        }

        global_type_info = emit_il_lookup_pal_return_type(expr->operand, globals);
        if (global_type_info != NULL) {
            return global_type_info;
        }

        return emit_il_get_or_register_type(globals, "int32", "int32");
    }

    // if this is a cast, we may need to add this type
    if (expr->kind == expression_kind_cast) {
        il_typeinfo* cast_type_info = il_typeinfo_parse_il_typeinfo(NULL, expr->operand);
        if (cast_type_info == NULL) {
            fprintf(stderr, "err: failed to generate type info for cast type %s\n", expr->operand);
            return NULL;
        }

        // add to the global types
        il_typeinfo_collection_add(globals, cast_type_info);

        return cast_type_info;
    }

    if (expr->kind == expression_kind_macro) {
        if (expr->right != NULL) {
            return lookup_type_info_by_expression(expr->right, local, globals);
        }
        if (expr->left != NULL) {
            return lookup_type_info_by_expression(expr->left, local, globals);
        }
        if (expr->operand != NULL && strcmp(expr->operand, "NULL") == 0) {
            return emit_il_get_or_register_type(globals, "object", "object");
        }

        return emit_il_get_or_register_type(globals, "int32", "int32");
    }

    if (expr->kind == expression_kind_operator ||
        expr->kind == expression_kind_compound_expression) {
        il_typeinfo* left_type_info = expr->left != NULL ? lookup_type_info_by_expression(expr->left, local, globals) : NULL;
        if (left_type_info != NULL) {
            return left_type_info;
        }

        if (expr->right != NULL) {
            il_typeinfo* right_type_info = lookup_type_info_by_expression(expr->right, local, globals);
            if (right_type_info != NULL) {
                return right_type_info;
            }
        }

        return il_typeinfo_lookup(globals, "int32");
    }

    if (emit_il_should_warn_inference_once(expr->kind, expr->operand) != 0) {
        fprintf(stderr,
                "// warn: unable to infer IL type for operand '%s' (expression kind %d); continuing with contextual lowering\n",
                expr->operand != NULL ? expr->operand : "<null>",
                (int)expr->kind);
    }
    return NULL;
}

int emit_il_basic_blocks(list* basic_blocks, 
                          il_typeinfo* parent_type_info,
                          il_typeinfo_collection* locals, 
                          il_typeinfo_collection* globals) {
    // emit the basic blocks in IL syntax
    if (basic_blocks == NULL) return 0;

    for(int i=0; i<basic_blocks->length; i++) {
        basic_block* block = (basic_block*)basic_blocks->values[i];
        if (block == NULL) continue;

        // emit the block
        variable_def* variable = NULL;
        char label_start[64] = {0};
        char label_false[64] = {0};
        char label_end[64] = {0};
        char label_continue[64] = {0};
        int added_if_break_label = 0;
        il_typeinfo* continue_typeinfo = NULL;
        il_typeinfo* break_typeinfo = NULL;
        il_typeinfo* type_info = NULL;
        switch(block->kind) {
        case basic_block_kind_expression:
            // check for null expression and continue
            if (block->expression == NULL) continue;

            if (block->expression->operator != NULL && is_assignment(block->expression->operator)) {
                emit_il_comment(
                    "evaluate assignment statement%s%s",
                    block->expression->operand != NULL ? ": " : "",
                    block->expression->operand != NULL ? block->expression->operand : "");
            }
            else if (block->expression->function_parameters != NULL) {
                emit_il_comment(
                    "evaluate function call%s%s",
                    block->expression->operand != NULL ? ": " : "",
                    block->expression->operand != NULL ? block->expression->operand : "");
            }
            else {
                emit_il_comment(
                    "evaluate expression statement%s%s",
                    block->expression->operand != NULL ? ": " : "",
                    block->expression->operand != NULL ? block->expression->operand : "");
            }

            // get type info for this expression
            type_info = lookup_type_info_by_expression(block->expression, locals, globals);

            if (type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for expression block %d\n", i);
                return 0;
            }

            // emit the expression
            if (emit_il_expression(block->expression, type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to emit expression block %d\n", i);
                return 0;
            }

            if (expression_statement_needs_pop(block->expression, type_info) == 1) {
                emit_il_comment("discard the unused result of the expression statement");
                emit_op_pop(&g_emit_ctx);
            }
            break;

        case basic_block_kind_variable:
            // this is a variable block, emit the variable
            variable_collection* cur = block->variable;
            while (cur != NULL) {
                variable = cur->variable;
                if (emit_il_variable(variable, emit_il_variable_kind_load_and_store, locals, globals) != 1) {
                    fprintf(stderr, "err: failed to emit variable block %d\n", i);
                    return 0;
                }
                cur = cur->next;
            }
            break;

        case basic_block_kind_return:
            emit_il_comment("return from the current method");

            // given this is a return, use the type info from the function's return type
            if (block->expression != NULL) {
                il_typeinfo* return_expression_type = NULL;
                emit_il_comment("compute the return value");
                return_expression_type = emit_il_expression(block->expression, parent_type_info, locals, globals, expression_extension_none);
                if (return_expression_type == NULL) {
                    fprintf(stderr, "err: failed to emit return block %d\n", i);
                    return 0;
                }

                if ((parent_type_info->attributes & il_typeinfo_attributes_string) != 0 &&
                    (return_expression_type->attributes & il_typeinfo_attributes_string) == 0) {
                    if ((return_expression_type->attributes & il_typeinfo_attributes_array) != 0 &&
                        (return_expression_type->attributes & il_typeinfo_attributes_char) != 0) {
                        emit_il_comment("convert char[] to string");
                        emit_op_call(&g_emit_ctx, "string PALIL::char_buffer_to_string(char[])");
                    }
                }

                if ((parent_type_info->attributes & il_typeinfo_attributes_void) != 0 &&
                    expression_statement_needs_pop(block->expression, return_expression_type) == 1) {
                    emit_il_comment("discard the computed return expression for this void function");
                    emit_op_pop(&g_emit_ctx);
                }
            }

            // emit return
            emit_op_ret(&g_emit_ctx);
            break;

        case basic_block_kind_if:
            emit_il_comment("begin if statement");

            // get type info for this expression
            type_info = lookup_type_info_by_expression(block->if_expression, locals, globals);
            if (type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for if expression block %d\n", i);
                return 0;
            }

            // create labels
            sprintf_s(label_false, sizeof(label_false), "if_false_%d", emit_il_label_counter++);
            sprintf_s(label_end, sizeof(label_end), "if_end_%d", emit_il_label_counter++);

            // Synthesize a break label for this if block.
            // For switch-converted if-chains, always push a new break label
            // that shadows any enclosing loop break (LIFO lookup will find ours first).
            // For plain if blocks, only add one when no enclosing construct provides one.
            break_typeinfo = il_typeinfo_lookup(locals, "break");
            if (break_typeinfo == NULL || block->is_switch) {
                break_typeinfo = il_typeinfo_parse_label_by_name("break", label_end);
                if (break_typeinfo == NULL) {
                    fprintf(stderr, "err: failed to create break label type info\n");
                    return 0;
                }
                il_typeinfo_collection_add(locals, break_typeinfo);
                added_if_break_label = 1;
            }

            // emit the if block
            emit_il_comment("evaluate the if condition");
            if (emit_il_expression(block->if_expression, type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to emit if block %d\n", i);
                if (added_if_break_label != 0) {
                    il_typeinfo_collection_remove(locals, break_typeinfo);
                    il_typeinfo_destroy(break_typeinfo);
                }
                return 0;
            }

            // branch if false
            emit_il_comment("branch to the else path when the condition is false");
            emit_op_brfalse(&g_emit_ctx, label_false);

            // emit the true block
            if (block->if_true_body == NULL) {
                // if there is no true body, emit a nop
                emit_op_nop(&g_emit_ctx);
            }
            else {
                emit_il_comment("begin true branch");
                if (emit_il_basic_blocks(block->if_true_body, parent_type_info, locals, globals) != 1) {
                    fprintf(stderr, "err: failed to emit true block %d\n", i);
                    if (added_if_break_label != 0) {
                        il_typeinfo_collection_remove(locals, break_typeinfo);
                        il_typeinfo_destroy(break_typeinfo);
                    }
                    return 0;
                }
            }            

            // branch to the end
            emit_il_comment("skip the else branch after the true branch completes");
            emit_op_br(&g_emit_ctx, label_end);

            // emit the false block
            emit_il_comment("else-branch label");
            fprintf(emit_output, "    %s:\n", label_false); // this is the label for the false block
            if (block->if_false_body == NULL) {
                // if there is no false body, emit a nop
                emit_op_nop(&g_emit_ctx);
            }
            else {
                // emit the false body
                emit_il_comment("begin false branch");
                if (emit_il_basic_blocks(block->if_false_body, parent_type_info, locals, globals) != 1) {
                    fprintf(stderr, "err: failed to emit false block %d\n", i);
                    if (added_if_break_label != 0) {
                        il_typeinfo_collection_remove(locals, break_typeinfo);
                        il_typeinfo_destroy(break_typeinfo);
                    }
                    return 0;
                }
            }

            // add label of the end
            emit_il_comment("end-of-if label");
            fprintf(emit_output, "    %s:\n", label_end); // this is the label for the end of the if block

            // clean up
            if (added_if_break_label != 0) {
                il_typeinfo_collection_remove(locals, break_typeinfo);
                il_typeinfo_destroy(break_typeinfo);
            }
            break;

        case basic_block_kind_continue:
            emit_il_comment("jump to the loop continue label");
            // search for the local continue label
            continue_typeinfo = il_typeinfo_lookup(locals, "continue");
            if (continue_typeinfo == NULL) {
                fprintf(stderr, "err: continue label not found in local type info\n");
                return 0;
            }
            // emit the continue label
            emit_op_br(&g_emit_ctx, continue_typeinfo->use_type_name);
            break;

        case basic_block_kind_break:
            emit_il_comment("jump to the loop break label");
            // search for the local break label
            break_typeinfo = il_typeinfo_lookup(locals, "break");
            if (break_typeinfo == NULL) {
                fprintf(stderr, "err: break label not found in local type info\n");
                return 0;
            }
            // emit the break label
            emit_op_br(&g_emit_ctx, break_typeinfo->use_type_name);
            break;

        case basic_block_kind_goto_destination:
            // emit the goto destination label
            emit_il_comment("goto target label %s", block->goto_label);
            fprintf(emit_output, "    %s:\n", block->goto_label);
            break;

        case basic_block_kind_goto_source:
            emit_il_comment("jump to label %s", block->goto_label);
            // emit the goto source label
            emit_op_br(&g_emit_ctx, block->goto_label);
            break;

        case basic_block_kind_while:
            emit_il_comment("begin while loop");
            // emit the while block
            sprintf_s(label_start, sizeof(label_start), "while_start_%d", emit_il_label_counter++);
            sprintf_s(label_end, sizeof(label_end), "while_end_%d", emit_il_label_counter++);

            // add a local label (used for continues and break)
            // HACK - this relies on the fact that il_typeinfo_collection_add adds to the end of the list
            //        in the event that there are nested loops, this will continue to work
            continue_typeinfo = il_typeinfo_parse_label_by_name("continue", label_start);
            if (continue_typeinfo == NULL) {
                fprintf(stderr, "err: failed to create continue label type info\n");
                return 0;
            }
            il_typeinfo_collection_add(locals, continue_typeinfo);
            break_typeinfo = il_typeinfo_parse_label_by_name("break", label_end);
            if (break_typeinfo == NULL) {
                fprintf(stderr, "err: failed to create break label type info\n");
                return 0;
            }
            il_typeinfo_collection_add(locals, break_typeinfo);

            // get type info for this expression
            type_info = lookup_type_info_by_expression(block->loop_expression, locals, globals);

            if (type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for while expression block %d\n", i);
                il_typeinfo_collection_remove(locals, continue_typeinfo);
                il_typeinfo_destroy(continue_typeinfo);
                il_typeinfo_collection_remove(locals, break_typeinfo);
                il_typeinfo_destroy(break_typeinfo);
                return 0;
            }

            // emit the condition
            emit_il_comment("while-loop header label");
            fprintf(emit_output, "    %s:\n", label_start); // this is the label for the start of the while block
            emit_il_comment("evaluate the while condition");
            if (emit_il_expression(block->loop_expression, type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to emit while block %d\n", i);
                il_typeinfo_collection_remove(locals, continue_typeinfo);
                il_typeinfo_destroy(continue_typeinfo);
                il_typeinfo_collection_remove(locals, break_typeinfo);
                il_typeinfo_destroy(break_typeinfo);
                return 0;
            }

            // branch if false
            emit_il_comment("exit the loop when the condition is false");
            emit_op_brfalse(&g_emit_ctx, label_end);

            // emit the body
            emit_il_comment("execute the while-loop body");
            if (emit_il_basic_blocks(block->loop_body, parent_type_info, locals, globals) != 1) {
                fprintf(stderr, "err: failed to emit while body block %d\n", i);
                il_typeinfo_collection_remove(locals, continue_typeinfo);
                il_typeinfo_destroy(continue_typeinfo);
                il_typeinfo_collection_remove(locals, break_typeinfo);
                il_typeinfo_destroy(break_typeinfo);
                return 0;
            }

            // branch to the start of the condition
            emit_il_comment("repeat the while loop");
            emit_op_br(&g_emit_ctx, label_start);

            // add label of the end
            emit_il_comment("while-loop exit label");
            fprintf(emit_output, "    %s:\n", label_end); // this is the label for the end of the while block

            // remove the continue type info
            il_typeinfo_collection_remove(locals, continue_typeinfo);
            il_typeinfo_destroy(continue_typeinfo);
            il_typeinfo_collection_remove(locals, break_typeinfo);
            il_typeinfo_destroy(break_typeinfo);
            break;

        case basic_block_kind_do_while:
            emit_il_comment("begin do-while loop");
            // emit the do-while block
            sprintf_s(label_start, sizeof(label_start), "do_while_start_%d", emit_il_label_counter++);
            sprintf_s(label_end, sizeof(label_end), "do_while_end_%d", emit_il_label_counter++);

            // add a local label (used for continues and break)
            // HACK - this relies on the fact that il_typeinfo_collection_add adds to the end of the list
            //        in the event that there are nested loops, this will continue to work
            continue_typeinfo = il_typeinfo_parse_label_by_name("continue", label_start);
            if (continue_typeinfo == NULL) {
                fprintf(stderr, "err: failed to create continue label type info\n");
                return 0;
            }
            il_typeinfo_collection_add(locals, continue_typeinfo);
            break_typeinfo = il_typeinfo_parse_label_by_name("break", label_end);
            if (break_typeinfo == NULL) {
                fprintf(stderr, "err: failed to create break label type info\n");
                return 0;
            }
            il_typeinfo_collection_add(locals, break_typeinfo);

            // get type info for this expression
            type_info = lookup_type_info_by_expression(block->loop_expression, locals, globals);

            if (type_info == NULL) {
                fprintf(stderr, "err: failed to find type info for while expression block %d\n", i);
                il_typeinfo_collection_remove(locals, continue_typeinfo);
                il_typeinfo_destroy(continue_typeinfo);
                il_typeinfo_collection_remove(locals, break_typeinfo);
                il_typeinfo_destroy(break_typeinfo);
                return 0;
            }

            // emit the start
            emit_il_comment("do-while body label");
            fprintf(emit_output, "    %s:\n", label_start); // this is the label for the start of the while block

            // emit the body
            emit_il_comment("execute the do-while body");
            if (emit_il_basic_blocks(block->loop_body, parent_type_info, locals, globals) != 1) {
                fprintf(stderr, "err: failed to emit while body block %d\n", i);
                il_typeinfo_collection_remove(locals, continue_typeinfo);
                il_typeinfo_destroy(continue_typeinfo);
                il_typeinfo_collection_remove(locals, break_typeinfo);
                il_typeinfo_destroy(break_typeinfo);
                return 0;
            }

            // emit the condition
            emit_il_comment("evaluate the do-while condition");
            if (emit_il_expression(block->loop_expression, type_info, locals, globals, expression_extension_none) == NULL) {
                fprintf(stderr, "err: failed to emit while block %d\n", i);
                il_typeinfo_collection_remove(locals, continue_typeinfo);
                il_typeinfo_destroy(continue_typeinfo);
                il_typeinfo_collection_remove(locals, break_typeinfo);
                il_typeinfo_destroy(break_typeinfo);
                return 0;
            }

            // branch if false
            emit_il_comment("exit the do-while loop when the condition is false");
            emit_op_brfalse(&g_emit_ctx, label_end);
            emit_il_comment("repeat the do-while loop");
            emit_op_br(&g_emit_ctx, label_start);

            // add label of the end
            emit_il_comment("do-while exit label");
            fprintf(emit_output, "    %s:\n", label_end); // this is the label for the end of the while block

            // remove the continue type info
            il_typeinfo_collection_remove(locals, continue_typeinfo);
            il_typeinfo_destroy(continue_typeinfo);
            il_typeinfo_collection_remove(locals, break_typeinfo);
            il_typeinfo_destroy(break_typeinfo);
            break;

        case basic_block_kind_for:
            emit_il_comment("begin for loop");

            // emit the for block
            sprintf_s(label_start, sizeof(label_start), "for_start_%d", emit_il_label_counter++);
            sprintf_s(label_end, sizeof(label_end), "for_end_%d", emit_il_label_counter++);
            {
                const char* continue_label = emit_il_find_for_increment_label(block->loop_body);
                if (continue_label != NULL && continue_label[0] != '\0') {
                    strcpy_s(label_continue, sizeof(label_continue), continue_label);
                }
                else {
                    strcpy_s(label_continue, sizeof(label_continue), label_start);
                }
            }

            // add a local label (used for continues)
            // HACK - this relies on the fact that il_typeinfo_collection_add adds to the end
            //        in the event that there are nested loops, this will continue to work
            continue_typeinfo = il_typeinfo_parse_label_by_name("continue", label_continue);
            if (continue_typeinfo == NULL) {
                fprintf(stderr, "err: failed to create continue label type info\n");
                return 0;
            }
            il_typeinfo_collection_add(locals, continue_typeinfo);
            break_typeinfo = il_typeinfo_parse_label_by_name("break", label_end);
            if (break_typeinfo == NULL) {
                fprintf(stderr, "err: failed to create break label type info\n");
                return 0;
            }
            il_typeinfo_collection_add(locals, break_typeinfo);

            // emit the initialization
            if (block->loop_initialization != NULL) {
                emit_il_comment("run the for-loop initializer");
                // emit the initialization variables
                variable_collection* cur = block->loop_initialization;
                while (cur != NULL) {
                    variable_def* variable = cur->variable;
                    // For-loop initializers must always re-emit their initialization
                    // even if a same-named variable was already initialized in an earlier
                    // scope (e.g., multiple `for(int i=0;...)` in the same function share
                    // the same IL local slot via name, so the init is mandatory each time).
                    if (variable != NULL && variable->name != NULL) {
                        il_typeinfo* existing = il_typeinfo_lookup(locals, variable->name);
                        if (existing != NULL) {
                            existing->is_initialization_emitted = 0;
                        }
                    }
                    if (emit_il_variable(variable, emit_il_variable_kind_load_and_store, locals, globals) != 1) {
                        fprintf(stderr, "err: failed to emit for initialization variable %s\n", variable->name);
                        il_typeinfo_collection_remove(locals, continue_typeinfo);
                        il_typeinfo_destroy(continue_typeinfo);
                        il_typeinfo_collection_remove(locals, break_typeinfo);
                        il_typeinfo_destroy(break_typeinfo);
                        return 0;
                    }
                    cur = cur->next;
                }
            }
            // emit the start label
            emit_il_comment("for-loop header label");
            fprintf(emit_output, "    %s:\n", label_start); // this is the label for the

            // get type info for this expression
            type_info = lookup_type_info_by_expression(block->loop_expression, locals, globals);

            // emit the condition
            if (block->loop_expression != NULL) {
                emit_il_comment("evaluate the for-loop condition");
                if (emit_il_expression(block->loop_expression, type_info, locals, globals, expression_extension_none) == NULL) {
                    fprintf(stderr, "err: failed to emit for condition block %d\n", i);
                    il_typeinfo_collection_remove(locals, continue_typeinfo);
                    il_typeinfo_destroy(continue_typeinfo);
                    il_typeinfo_collection_remove(locals, break_typeinfo);
                    il_typeinfo_destroy(break_typeinfo);
                    return 0;
                }
            }

            if (block->loop_expression != NULL) {
                emit_il_comment("exit the loop when the for condition is false");
                emit_op_brfalse(&g_emit_ctx, label_end);
            }

            // emit the body
            emit_il_comment("execute the for-loop body");
            if (emit_il_basic_blocks(block->loop_body, parent_type_info, locals, globals) != 1) {
                    fprintf(stderr, "err: failed to emit for body block %d\n", i);
                    il_typeinfo_collection_remove(locals, continue_typeinfo);
                    il_typeinfo_destroy(continue_typeinfo);
                    il_typeinfo_collection_remove(locals, break_typeinfo);
                    il_typeinfo_destroy(break_typeinfo);
                    return 0;
            }   

            // branch to the start of the condition
            emit_il_comment("jump back to re-check the for-loop condition");
            emit_op_br(&g_emit_ctx, label_start);

            // add label of the end
            emit_il_comment("for-loop exit label");
            fprintf(emit_output, "    %s:\n", label_end); // this is the label for the
            
            // end of the for block
            // remove the continue type info
            il_typeinfo_collection_remove(locals, continue_typeinfo);
            il_typeinfo_destroy(continue_typeinfo);
            il_typeinfo_collection_remove(locals, break_typeinfo);
            il_typeinfo_destroy(break_typeinfo);
            break;

        case basic_block_kind_scopechange:
            // todo
            break;

        default:
            fprintf(stderr, "err: unknown basic block kind %d\n", block->kind);
            return 1;
        }
    }

    return 1;
}

int emit_il_method_locals(
        list* basic_blocks, 
        il_typeinfo_collection* locals, 
        il_typeinfo_collection* globals) {
    if (basic_blocks == NULL) return 0;
    
    for(int i=0; i<basic_blocks->length; i++) {
        basic_block* block = (basic_block*)basic_blocks->values[i];
        if (block == NULL) continue;
    
        // this is a variable, emit the init
        variable_collection* cur = block->variable;
        if (cur == NULL) {
            // check if there is a loop initialization variable collection
            cur = block->loop_initialization;
        }
        while (cur != NULL) {
            variable_def* variable = cur->variable;
            if (variable == NULL) {
                cur = cur->next;
                continue;
            }

            if (variable->name == NULL &&
                (variable->type_name == NULL || variable->type_name[0] == '\0') &&
                variable->initialization_expression != NULL) {
                cur = cur->next;
                continue;
            }

            // get type info for this variable
            il_typeinfo* local_type_info = il_typeinfo_parse_variable_def(variable, il_typeinfo_attributes_none, globals);
            if (local_type_info == NULL) {
                // try getting the type information using local context (eg. in the case of auto may need a local variable to infer type)
                if (variable->initialization_expression != NULL) {
                    // return a new il_typeinfo (if used lookup, would need to make a copy)
                    local_type_info = il_typeinfo_parse_variable_def(variable, il_typeinfo_attributes_none, locals);
                }
                if (local_type_info == NULL) {
                    fprintf(stderr, "err: failed to find type info for local variable %s\n", variable->name);
                    return 0;
                }
            }

            if ((local_type_info->attributes & il_typeinfo_attributes_delegate) &&
                variable->array_sizes != NULL &&
                variable->array_sizes->length > 0) {
                fprintf(stderr, "err: delegate arrays are not yet supported in IL locals for %s\n", variable->name);
                il_typeinfo_destroy(local_type_info);
                return 0;
            }

            // add to local collection
            local_type_info->kind = il_typeinfo_kind_local;
            il_typeinfo_collection_add(locals, local_type_info);

            // check if this is an array with initialization
            if (variable->array_sizes != NULL && variable->array_sizes->length > 0) {
                if (emit_il_locals_max_array_dimension < variable->array_sizes->length) {
                    // update the max array dimension
                    emit_il_locals_max_array_dimension = variable->array_sizes->length;
                }
            }

            // emit the local variable
            if (emit_il_locals_count > 0) {
                fprintf(emit_output, ",\n                  ");
            }
            if (local_type_info->is_il_keyword) {
                fprintf(emit_output, "%s '%s'", local_type_info->use_type_name, variable->name);
            }
            else {
                fprintf(emit_output, "%s %s", local_type_info->use_type_name, variable->name);
            }

            // advance
            emit_il_locals_count++;
            cur = cur->next;
        }

        // recursively iterate through inner basic blocks
        if (block->if_true_body != NULL) {
            if (emit_il_method_locals(block->if_true_body, locals, globals) != 1) {
                return 0;
            }
        }
        if (block->if_false_body != NULL) {
            if (emit_il_method_locals(block->if_false_body, locals, globals) != 1) {
                return 0;
            }
        }
        if (block->loop_body != NULL) {
            if (emit_il_method_locals(block->loop_body, locals, globals) != 1) {
                return 0;
            }
        }
    }

    return 1;
}

int emit_il_method(
    function_def* function, 
    il_typeinfo* type_info, 
    il_typeinfo_collection* globals) {
    FILE* previous_output = NULL;
    FILE* staged_output = NULL;
    il_typeinfo_collection* locals = NULL;
    char params[1024] = { 0 };
    char issue_buffer[512] = { 0 };
    int ret = 1;

    if (function == NULL) return 0;

    if (function->kind == function_kind_none) {
        return 1;
    }

    locals = il_typeinfo_collection_create();
    if (locals == NULL) {
        fprintf(stderr, "err: failed to create local type collection\n");
        return 0;
    }

    if (build_emit_il_method_params(function, locals, globals, params, sizeof(params)) != 1) {
        il_typeinfo_collection_destroy(locals);
        return 0;
    }

    if (function->kind == function_kind_definition) {
        il_typeinfo_collection_destroy(locals);
        return 1;
    }

    if (function->kind == function_kind_pointer) {
        ret = emit_il_delegate(type_info->use_type_name, function->name, params);
        if (ret != 1) {
            fprintf(stderr, "err: failed to emit delegate for function pointer %s\n", function->name);
        }
        il_typeinfo_collection_destroy(locals);
        return ret;
    }

    if (tmpfile_s(&staged_output) != 0) {
        staged_output = NULL;
    }
    if (staged_output == NULL) {
        ret = emit_il_method_core(function, type_info, globals, locals, params);
        il_typeinfo_collection_destroy(locals);
        return ret;
    }

    previous_output = emit_output;
    emit_output = staged_output;
    g_emit_ctx.output = emit_output;
    ret = emit_il_method_core(function, type_info, globals, locals, params);
    fflush(staged_output);
    emit_output = previous_output;
    g_emit_ctx.output = emit_output;

    if (ret == 1) {
        if (copy_emit_il_output(staged_output, previous_output) != 1) {
            fclose(staged_output);
            il_typeinfo_collection_destroy(locals);
            return 0;
        }
    }
    else {
        find_last_emit_il_issue(staged_output, issue_buffer, sizeof(issue_buffer));
        if (emit_source_il_get_strict_unsupported() != 0) {
            if (issue_buffer[0] != '\0') {
                fprintf(emit_output, "%s (function %s)\n", issue_buffer, function->name);
            }
            else {
                fprintf(stderr, "err: IL emission is not yet supported for function %s\n", function->name);
            }
            ret = 0;
        }
        else {
            ret = emit_il_unsupported_method(function, type_info, params, issue_buffer);
        }
    }

    fclose(staged_output);
    il_typeinfo_collection_destroy(locals);
    return ret;
}

static int emit_source_il_internal(
    semanticizer_context* context) {
    list* all_functions = NULL;
    list* stdlib_functions = NULL;

	if (context == NULL) return 0;

    // create a collection for global types (structs, enums), variables, and functions
    il_typeinfo_collection* globals = il_typeinfo_collection_create();
    if (globals == NULL) {
        fprintf(stderr, "err: failed to create global type collection\n");
        return 0;
    }

    if (emit_il_get_or_register_type(globals, "void", "void") == NULL ||
        emit_il_get_or_register_type(globals, "int8", "int8") == NULL ||
        emit_il_get_or_register_type(globals, "uint8", "uint8") == NULL ||
        emit_il_get_or_register_type(globals, "int16", "int16") == NULL ||
        emit_il_get_or_register_type(globals, "uint16", "uint16") == NULL ||
        emit_il_get_or_register_type(globals, "int32", "int32") == NULL ||
        emit_il_get_or_register_type(globals, "uint32", "uint32") == NULL ||
        emit_il_get_or_register_type(globals, "int64", "int64") == NULL ||
        emit_il_get_or_register_type(globals, "uint64", "uint64") == NULL ||
        emit_il_get_or_register_type(globals, "size_t", "uint64") == NULL ||
        emit_il_get_or_register_type(globals, "float64", "double") == NULL ||
        emit_il_get_or_register_type(globals, "char", "char") == NULL ||
        emit_il_get_or_register_type(globals, "string", "char*") == NULL ||
        emit_il_get_or_register_type(globals, "object", "object") == NULL ||
        emit_il_get_or_register_type(globals, "object", "void*") == NULL ||
        emit_il_get_or_register_type(globals, "native int", "native int") == NULL) {
        fprintf(stderr, "err: failed to register builtin IL types\n");
        il_typeinfo_collection_destroy(globals);
        return 0;
    }

    if (emit_il_register_pal_class_types(globals) != 1 ||
        emit_il_register_managed_class_type(globals, EMIT_IL_VARARGS_STATE_NAME) == NULL) {
        fprintf(stderr, "err: failed to register PAL class types\n");
        il_typeinfo_collection_destroy(globals);
        return 0;
    }

    if (emit_il_register_pal_static_field(globals, "stdout", "class FILE") == NULL ||
        emit_il_register_pal_static_field(globals, "stderr", "class FILE") == NULL ||
        emit_il_register_pal_static_field(globals, "stdin", "class FILE") == NULL) {
        fprintf(stderr, "err: failed to register PAL stream fields\n");
        il_typeinfo_collection_destroy(globals);
        return 0;
    }

    all_functions = list_create((context->all_functions != NULL ? context->all_functions->length : 0) + standard_lib_function_count);
    if (all_functions == NULL) {
        fprintf(stderr, "err: failed to create function list for IL emission\n");
        il_typeinfo_collection_destroy(globals);
        return 0;
    }

    stdlib_functions = list_create(standard_lib_function_count);
    if (stdlib_functions == NULL) {
        fprintf(stderr, "err: failed to create stdlib function list for IL emission\n");
        list_destroy(all_functions);
        il_typeinfo_collection_destroy(globals);
        return 0;
    }

    if (context->all_functions != NULL) {
        for (int i = 0; i < context->all_functions->length; i++) {
            if (list_add(all_functions, context->all_functions->values[i]) != 0) {
                fprintf(stderr, "err: failed to queue function for IL emission\n");
                destroy_emit_il_temp_functions(all_functions, stdlib_functions);
                il_typeinfo_collection_destroy(globals);
                return 0;
            }
        }
    }

    // emit the il header
    reset_emitted_global_fields();
    emit_il_header(emit_il_has_user_main(all_functions));

    for (int i = 0; i < standard_lib_function_count; i++) {
        function_def* stdlib_func = standard_lib_create_function((standard_lib_function)i);
        if (stdlib_func == NULL) {
            fprintf(stderr, "err: failed to create standard library signature for IL emission\n");
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }

        if (list_add(all_functions, stdlib_func) != 0) {
            function_def_destroy(stdlib_func);
            fprintf(stderr, "err: failed to add standard library signature for IL emission\n");
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }

        list_add(stdlib_functions, stdlib_func);
    }

    //
	// emit all the types
    //
	for (int i = 0; i < context->all_types->length; i++) {
		type_def* type = (type_def*)context->all_types->values[i];

        // create a global record for this type
        il_typeinfo* type_info = il_typeinfo_parse_type_def(type, il_typeinfo_attributes_none, globals);
        if (type_info == NULL) {
            fprintf(stderr, "err: failed to create type info for a type definition\n");
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }

        // check that there is a type name
        if (type_info->owner_name == NULL || strlen(type_info->owner_name) == 0) {
            fprintf(emit_output, "// type name is NULL or empty\n");
            il_typeinfo_destroy(type_info);
            continue; 
        }

        // note: il_typeinfo_parse_type_def has already registered this type
        // into `globals` so that member parsing can resolve self-references.

        // emit the type
		if (emit_il_type(
                type, 
                type_info, 
                NULL, // locals
                globals) != 1) {
			fprintf(stderr, "err: failed to emit type\n");
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
			return 0;
		}
	}

    //
    // create typeinfos for all functions 
    //
	for (int i = 0; i < all_functions->length; i++) {
		function_def* func = (function_def*)all_functions->values[i];

        // create a type info for this function pointer or definition
        il_typeinfo* type_info = il_typeinfo_parse_function_def(func, il_typeinfo_attributes_none, globals);
        if (type_info == NULL) {
            fprintf(stderr, "err: failed to create type info for function pointer/definition %s\n", func->name);
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }

        // mark as a global and add
        type_info->kind = il_typeinfo_kind_global;
        il_typeinfo_collection_add(globals, type_info);

        // ensure return types also all have registered
        if (func->return_type != NULL) {
            il_typeinfo* return_type_info = il_typeinfo_lookup(globals, type_info->use_type_name);
            if (return_type_info == NULL) {
                // add type information for the return type
                return_type_info = il_typeinfo_parse_il_typeinfo(type_info, type_info->use_type_name);
                if (return_type_info == NULL) {
                    fprintf(stderr, "err: failed to create type info for function return type %s\n", func->return_type);
                    destroy_emit_il_temp_functions(all_functions, stdlib_functions);
                    il_typeinfo_collection_destroy(globals);
                    return 0;
                }
                il_typeinfo_collection_add(globals, return_type_info);
            }
        }

        // only emit function pointers/delegate classes now (others are later)
        if (func->kind != function_kind_pointer) continue;

        // emit delegate
        if (emit_il_method(func, type_info, globals) != 1) {
            fprintf(stderr, "err: failed to emit method %s\n", func->name);
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }
	}

    emit_il_varargs_support_type();
    emit_il_object_section("globals");
    if (emit_source_il_get_object_mode() == 0) {
        emit_il_type_header("Global");
    }

    //
	// emit variable definitions
    //
    int max_array_dimension = 0;
    for (int i = 0; i < context->all_variables->length; i++) {
        variable_def* variable = (variable_def*)context->all_variables->values[i];
        if (variable->kind == variable_kind_define) {
            // skip defines, as they are not supported in IL
            continue;
        }

        // create a type info for this variable (emit as static)
        il_typeinfo* type_info = il_typeinfo_parse_variable_def(variable, il_typeinfo_attributes_static, globals);
        if (type_info == NULL) {
            fprintf(stderr, "err: failed to create type info for variable %s\n", variable->name);
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }

        // mark as global and add
        type_info->kind = il_typeinfo_kind_global;
        il_typeinfo_collection_add(globals, type_info);

        // array dimensions
        if (variable->array_sizes != NULL && variable->array_sizes->length > max_array_dimension) {
            max_array_dimension = variable->array_sizes->length;
        }

        // emit the global variable definition
        if (emit_il_variable_definition(variable, type_info) != 1) {
            fprintf(stderr, "err: failed to emit global variable %s\n", variable->name);
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }
    }
    fprintf(emit_output, "\n");

    //
    // emit variable initialization - cctor for initialization
    //
    emit_il_object_section("init");
    emit_il_method_header("void",
        (char*)(emit_source_il_get_object_mode() != 0 ? emit_il_object_init_name() : ".cctor"),
        "");

    // add locals for the loop variables to initialize the arrays
    if (max_array_dimension > 0) {
        fprintf(emit_output, "    .locals init (");
        for (int i = 0; i < max_array_dimension; i++) {
            if (i != 0) fprintf(emit_output, ", ");
            fprintf(emit_output, "int32 V_%d", i);
        }
        fprintf(emit_output, ")\n");
    }

    // emit variable initialization
    for (int i = 0; i < context->all_variables->length; i++) {
        variable_def* variable = (variable_def*)context->all_variables->values[i];
        if (variable->kind == variable_kind_define) {
            // skip defines, as they are not supported in IL
            continue;
        }

        // emit the variable initialization
        if (emit_il_variable(variable, emit_il_variable_kind_global, NULL, globals) != 1) {
            fprintf(stderr, "err: failed to emit variable %s expression\n", variable->name);
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }
    }
    emit_il_method_footer((char*)(emit_source_il_get_object_mode() != 0 ? emit_il_object_init_name() : ".cctor"), 1);
        
    //
    // functions
    //
    emit_il_object_section("methods");
	for (int i = 0; i < all_functions->length; i++) {
		function_def* func = (function_def*)all_functions->values[i];
        // all but function pointers
        if (func->kind == function_kind_pointer) continue;

        // get the function type info
        il_typeinfo* type_info = il_typeinfo_lookup(globals, func->name);
        if (type_info == NULL) {
           fprintf(stderr, "err: failed to find type info for function %s\n", func->name);
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }

        // emit the method 
        if (emit_il_method(func, type_info, globals) != 1) {
            fprintf(stderr, "err: failed to emit method %s\n", func->name);
            destroy_emit_il_temp_functions(all_functions, stdlib_functions);
            il_typeinfo_collection_destroy(globals);
            return 0;
        }
	}

    if (emit_il_emit_entrypoint_bridge(globals) != 1) {
        fprintf(stderr, "err: failed to emit executable entrypoint bridge\n");
        destroy_emit_il_temp_functions(all_functions, stdlib_functions);
        il_typeinfo_collection_destroy(globals);
        return 0;
    }

    if (emit_source_il_get_object_mode() == 0) {
        emit_il_type_footer("Global");
    }
    else {
        emit_il_object_section("end");
    }

    // destroy the global types collection
    destroy_emit_il_temp_functions(all_functions, stdlib_functions);
    il_typeinfo_collection_destroy(globals);

    return 1;
}

int emit_source_il_to_file(semanticizer_context* context, FILE* output) {
    FILE* previous_output = emit_output;
    emit_output = output != NULL ? output : stdout;
    g_emit_ctx.output = emit_output;
    g_emit_ctx.stack = &shadow_stack;
    g_emit_ctx.auto_coerce = 1;
    int ret = emit_source_il_internal(context);
    emit_output = previous_output;
    g_emit_ctx.output = emit_output;
    return ret;
}

int emit_source_il(semanticizer_context* context) {
    return emit_source_il_to_file(context, stdout);
}
