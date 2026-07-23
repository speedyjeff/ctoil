#include "emit_il_ops.h"
#include <string.h>
#include <stdio.h>

// These wrappers centralize raw IL text emission and keep a best-effort shadow
// model of the CIL evaluation stack.  The shadow stack is diagnostic only; the
// main emitter still owns semantic type decisions.

// --- Signature parsing for call stack tracking ---

// Count parameters in an IL signature's parameter list (between parens).
// Returns 0 for "()", counts commas+1 otherwise, skipping nested <>.
static int count_signature_params(const char* signature) {
    int sig_len = (int)strlen(signature);
    int open_pos = -1;
    int close_pos = -1;
    int i;

    // Use the last '(' so method names or generic owner names do not confuse the scan.
    for (i = 0; i < sig_len; i++) {
        if (signature[i] == '(') open_pos = i;
    }
    if (open_pos < 0) return 0;

    // Find matching ')'
    close_pos = open_pos + 1;
    while (close_pos < sig_len && signature[close_pos] != ')') close_pos++;
    if (close_pos == open_pos + 1) return 0; // "()"

    int count = 1;
    int angle_depth = 0;
    for (i = open_pos + 1; i < close_pos; i++) {
        if (signature[i] == '<') angle_depth++;
        else if (signature[i] == '>') angle_depth--;
        else if (signature[i] == ',' && angle_depth == 0) count++;
    }
    return count;
}

// Check if signature returns void (i.e., nothing pushed after call).
static int signature_returns_void(const char* signature) {
    int start = 0;
    if (strncmp(signature, "instance ", 9) == 0) start = 9;
    return signature[start] == 'v' && signature[start+1] == 'o' &&
           signature[start+2] == 'i' && signature[start+3] == 'd' &&
           signature[start+4] == ' ';
}

// Check if signature is an instance method (has "instance" prefix).
static int signature_is_instance(const char* signature) {
    return strncmp(signature, "instance ", 9) == 0;
}

// Extract the return type name from a signature for shadow stack tracking.
// Writes into buffer (e.g., "int32", "string", "class MyType").
static void signature_return_type_name(const char* signature, char* buffer, int buffer_size) {
    int start = 0;
    int sig_len = (int)strlen(signature);
    if (strncmp(signature, "instance ", 9) == 0) start = 9;

    // Find "::" which separates class::method
    int colon_pos = -1;
    int i;
    for (i = start; i < sig_len - 1; i++) {
        if (signature[i] == ':' && signature[i + 1] == ':') {
            colon_pos = i;
            break;
        }
    }
    if (colon_pos < 0) {
        strcpy_s(buffer, buffer_size, "<?>");
        return;
    }

    // Walk backwards from :: to find the space separating return type from class name
    int class_start = colon_pos;
    while (class_start > start && signature[class_start - 1] != ' ') class_start--;

    int len = class_start - start;
    if (len > 0 && signature[start + len - 1] == ' ') len--;
    if (len <= 0 || len >= buffer_size) {
        strcpy_s(buffer, buffer_size, "<?>");
        return;
    }
    // Copy using snprintf with a format that extracts the substring
    snprintf(buffer, buffer_size, "%.*s", len, signature + start);
}

// Map a return type name to shadow stack attributes.
static il_typeinfo_attributes return_type_to_attrs(const char* type_name) {
    // This intentionally tracks eval-stack categories, not full source types.
    if (strcmp(type_name, "int32") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(type_name, "uint32") == 0) return il_typeinfo_attributes_32bits | il_typeinfo_attributes_unsigned;
    if (strcmp(type_name, "int64") == 0) return il_typeinfo_attributes_64bits;
    if (strcmp(type_name, "uint64") == 0) return il_typeinfo_attributes_64bits | il_typeinfo_attributes_unsigned;
    if (strcmp(type_name, "int16") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(type_name, "int8") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(type_name, "uint8") == 0) return il_typeinfo_attributes_32bits | il_typeinfo_attributes_unsigned;
    if (strcmp(type_name, "float32") == 0) return il_typeinfo_attributes_real | il_typeinfo_attributes_32bits;
    if (strcmp(type_name, "float64") == 0) return il_typeinfo_attributes_real | il_typeinfo_attributes_64bits;
    if (strcmp(type_name, "bool") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(type_name, "char") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(type_name, "native int") == 0) return il_typeinfo_attributes_native_int;
    if (strcmp(type_name, "native uint") == 0) return il_typeinfo_attributes_native_int | il_typeinfo_attributes_unsigned;
    if (strcmp(type_name, "string") == 0) return il_typeinfo_attributes_string;
    if (strcmp(type_name, "object") == 0) return il_typeinfo_attributes_class;
    if (strncmp(type_name, "class ", 6) == 0) return il_typeinfo_attributes_class;
    if (strncmp(type_name, "valuetype ", 10) == 0) return il_typeinfo_attributes_class;
    // Arrays (e.g., "int32[]", "string[]", "object[]")
    if (strchr(type_name, '[') != NULL) return il_typeinfo_attributes_class | il_typeinfo_attributes_array;
    // Unknown — treat as class reference (safe for stack depth tracking)
    return il_typeinfo_attributes_class;
}

// Update shadow stack for a call/callvirt instruction.
static void emit_call_stack_update(emit_il_ctx* ctx, const char* signature, int is_callvirt) {
    int param_count = count_signature_params(signature);
    int is_instance = signature_is_instance(signature) || is_callvirt;
    int returns_void = signature_returns_void(signature);

    // Pop: params + "this" (for instance methods)
    for (int i = 0; i < param_count; i++) {
        emit_il_stack_pop(ctx->stack, "call.arg");
    }
    if (is_instance) {
        emit_il_stack_pop(ctx->stack, "call.this");
    }

    // Push return value (if non-void)
    if (!returns_void) {
        char ret_type[128] = {0};
        signature_return_type_name(signature, ret_type, sizeof(ret_type));
        il_typeinfo_attributes attrs = return_type_to_attrs(ret_type);
        emit_il_stack_push_attrs(ctx->stack, attrs, ret_type);
    }
}

// --- Static helpers for auto-coercion ---

static il_typeinfo_attributes conv_suffix_to_attrs(const char* suffix) {
    // conv.i1/i2 leave int32-category values on the CIL eval stack.
    if (suffix == NULL) return il_typeinfo_attributes_none;
    if (strcmp(suffix, "i") == 0) return il_typeinfo_attributes_native_int;
    if (strcmp(suffix, "u") == 0) return il_typeinfo_attributes_native_int | il_typeinfo_attributes_unsigned;
    if (strcmp(suffix, "i1") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(suffix, "u1") == 0) return il_typeinfo_attributes_32bits | il_typeinfo_attributes_unsigned;
    if (strcmp(suffix, "i2") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(suffix, "u2") == 0) return il_typeinfo_attributes_32bits | il_typeinfo_attributes_unsigned;
    if (strcmp(suffix, "i4") == 0) return il_typeinfo_attributes_32bits;
    if (strcmp(suffix, "u4") == 0) return il_typeinfo_attributes_32bits | il_typeinfo_attributes_unsigned;
    if (strcmp(suffix, "i8") == 0) return il_typeinfo_attributes_64bits;
    if (strcmp(suffix, "u8") == 0) return il_typeinfo_attributes_64bits | il_typeinfo_attributes_unsigned;
    if (strcmp(suffix, "r4") == 0) return il_typeinfo_attributes_real | il_typeinfo_attributes_32bits;
    if (strcmp(suffix, "r8") == 0) return il_typeinfo_attributes_real | il_typeinfo_attributes_64bits;
    return il_typeinfo_attributes_none;
}

static const char* attrs_to_conv_suffix(il_typeinfo_attributes attrs) {
    // Prefer the widest category present; callers use this only for safe widening.
    if (attrs & il_typeinfo_attributes_real) {
        if (attrs & il_typeinfo_attributes_64bits) return "r8";
        return "r4";
    }
    if (attrs & il_typeinfo_attributes_native_int) {
        return (attrs & il_typeinfo_attributes_unsigned) ? "u" : "i";
    }
    if (attrs & il_typeinfo_attributes_64bits) {
        return (attrs & il_typeinfo_attributes_unsigned) ? "u8" : "i8";
    }
    if (attrs & il_typeinfo_attributes_32bits) {
        return (attrs & il_typeinfo_attributes_unsigned) ? "u4" : "i4";
    }
    return NULL;
}

// CIL eval-stack category for numeric coercion decisions.
// CIL normalizes 8/16-bit to int32 on the eval stack.
static il_typeinfo_attributes eval_stack_category(il_typeinfo_attributes attrs) {
    il_typeinfo_attributes numeric = attrs & (il_typeinfo_attributes_8bits |
        il_typeinfo_attributes_16bits | il_typeinfo_attributes_32bits |
        il_typeinfo_attributes_64bits | il_typeinfo_attributes_native_int |
        il_typeinfo_attributes_real | il_typeinfo_attributes_unsigned);
    if (numeric == 0) return il_typeinfo_attributes_none;
    if (attrs & il_typeinfo_attributes_real) {
        if (attrs & il_typeinfo_attributes_64bits) return il_typeinfo_attributes_real | il_typeinfo_attributes_64bits;
        return il_typeinfo_attributes_real | il_typeinfo_attributes_32bits;
    }
    if (attrs & il_typeinfo_attributes_64bits) return il_typeinfo_attributes_64bits;
    if (attrs & il_typeinfo_attributes_native_int) return il_typeinfo_attributes_native_int;
    return il_typeinfo_attributes_32bits;
}

// Coerce top of stack to expected type (rhs-only for binary ops).
// Only WIDENS (never narrows) to avoid incorrect coercions when
// the shadow stack is stale after untracked instructions (e.g. call).
static void emit_auto_coerce_top(emit_il_ctx* ctx, il_typeinfo_attributes expected) {
    if (ctx->auto_coerce == 0) return;
    emit_il_stack_entry* top = emit_il_stack_peek(ctx->stack);
    if (top == NULL) return;
    il_typeinfo_attributes actual_cat = eval_stack_category(top->attributes);
    il_typeinfo_attributes expected_cat = eval_stack_category(expected);
    if (actual_cat == il_typeinfo_attributes_none) return;
    if (expected_cat == il_typeinfo_attributes_none) return;
    if (actual_cat == expected_cat) return;
    // Only widen: int32→int64, int32→float, float32→float64, etc.
    // Never narrow (e.g. int64→int32) — that is likely a stale shadow stack.
    if (actual_cat & (il_typeinfo_attributes_64bits | il_typeinfo_attributes_native_int)) {
        if (expected_cat & il_typeinfo_attributes_32bits) return;
    }
    if ((actual_cat & il_typeinfo_attributes_real) && (actual_cat & il_typeinfo_attributes_64bits)) {
        if ((expected_cat & il_typeinfo_attributes_real) && (expected_cat & il_typeinfo_attributes_32bits)) return;
    }
    // Never coerce across float/int boundary — explicit AST-driven conv handles these
    if ((actual_cat & il_typeinfo_attributes_real) && !(expected_cat & il_typeinfo_attributes_real)) return;
    if (!(actual_cat & il_typeinfo_attributes_real) && (expected_cat & il_typeinfo_attributes_real)) return;
    const char* suffix = attrs_to_conv_suffix(expected);
    if (suffix == NULL) return;
    fprintf(ctx->output, "    conv.%s\n", suffix);
    emit_il_stack_replace_top(ctx->stack, expected, suffix);
}

// For binary ops: coerce rhs (top) to match lhs (second from top)
static void emit_binary_coerce_rhs(emit_il_ctx* ctx) {
    if (ctx->auto_coerce == 0) return;
    emit_il_stack_entry* rhs = emit_il_stack_peek_at(ctx->stack, 0);
    emit_il_stack_entry* lhs = emit_il_stack_peek_at(ctx->stack, 1);
    if (rhs == NULL || lhs == NULL) return;
    il_typeinfo_attributes lhs_cat = eval_stack_category(lhs->attributes);
    il_typeinfo_attributes rhs_cat = eval_stack_category(rhs->attributes);
    if (lhs_cat == il_typeinfo_attributes_none || rhs_cat == il_typeinfo_attributes_none) return;
    if (lhs_cat == rhs_cat) return;
    // Only coerce when rhs is wider than lhs (narrowing direction).
    // This is then blocked by the widen-only guard, effectively disabling
    // the coercion.  The explicit binary widening in emit_il_expression
    // handles widening based on AST type info which is more reliable than
    // the shadow stack (which is stale after untracked calls).
    // When lhs appears wider (e.g. 64-bit from stale entry) don't widen rhs.
    if (lhs_cat & il_typeinfo_attributes_64bits) {
        if (rhs_cat & il_typeinfo_attributes_32bits) return;
    }
    emit_auto_coerce_top(ctx, lhs->attributes);
}

// --- Constants and references ---

void emit_op_dup(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    dup\n");
    emit_il_stack_dup(ctx->stack);
}

void emit_op_pop(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    pop\n");
    emit_il_stack_pop(ctx->stack, "pop");
}

void emit_op_ldnull(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    ldnull\n");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_class, "object");
}

void emit_op_ldstr(emit_il_ctx* ctx, const char* str) {
    fprintf(ctx->output, "    ldstr \"%s\"\n", str);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_string, "string");
}

void emit_op_ldc_i4(emit_il_ctx* ctx, int value) {
    // Keep common constants compact for readable IL diffs.
    if (value == 0) fprintf(ctx->output, "    ldc.i4.0\n");
    else if (value == 1) fprintf(ctx->output, "    ldc.i4.1\n");
    else if (value < 0) fprintf(ctx->output, "    ldc.i4 %d\n", value);
    else fprintf(ctx->output, "    ldc.i4 0x%X\n", value);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_32bits, "int32");
}

void emit_op_ldc_i4_raw(emit_il_ctx* ctx, const char* operand) {
    // Used for bit-pattern constants such as INT_MIN where decimal formatting is misleading.
    fprintf(ctx->output, "    ldc.i4 %s\n", operand);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_32bits, "int32");
}

void emit_op_ldc_i8(emit_il_ctx* ctx, long long value) {
    fprintf(ctx->output, "    ldc.i8 0x%llX\n", value);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_64bits, "int64");
}

void emit_op_ldc_r4(emit_il_ctx* ctx, const char* value_str) {
    fprintf(ctx->output, "    ldc.r4 %s\n", value_str);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_real | il_typeinfo_attributes_32bits, "float32");
}

void emit_op_ldc_r8(emit_il_ctx* ctx, const char* value_str) {
    fprintf(ctx->output, "    ldc.r8 %s\n", value_str);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_real | il_typeinfo_attributes_64bits, "float64");
}

// --- Control flow ---

void emit_op_ret(emit_il_ctx* ctx) {
    emit_il_stack_reset(ctx->stack);
    fprintf(ctx->output, "    ret\n");
}

void emit_op_br(emit_il_ctx* ctx, const char* label) {
    fprintf(ctx->output, "    br %s\n", label);
}

void emit_op_brtrue(emit_il_ctx* ctx, const char* label) {
    fprintf(ctx->output, "    brtrue %s\n", label);
    emit_il_stack_pop(ctx->stack, "brtrue");
}

void emit_op_brfalse(emit_il_ctx* ctx, const char* label) {
    fprintf(ctx->output, "    brfalse %s\n", label);
    emit_il_stack_pop(ctx->stack, "brfalse");
}

void emit_op_nop(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    nop\n");
}

void emit_op_throw(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    throw\n");
    emit_il_stack_pop(ctx->stack, "throw");
}

// --- Arithmetic (binary: pop 2, push 1) ---

void emit_op_add(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    add\n");
    emit_il_stack_pop(ctx->stack, "add.rhs");
}

void emit_op_sub(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    sub\n");
    emit_il_stack_pop(ctx->stack, "sub.rhs");
}

void emit_op_mul(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    mul\n");
    emit_il_stack_pop(ctx->stack, "mul.rhs");
}

void emit_op_div(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    div\n");
    emit_il_stack_pop(ctx->stack, "div.rhs");
}

void emit_op_rem(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    rem\n");
    emit_il_stack_pop(ctx->stack, "rem.rhs");
}

void emit_op_and(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    and\n");
    emit_il_stack_pop(ctx->stack, "and.rhs");
}

void emit_op_or(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    or\n");
    emit_il_stack_pop(ctx->stack, "or.rhs");
}

void emit_op_xor(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    xor\n");
    emit_il_stack_pop(ctx->stack, "xor.rhs");
}

void emit_op_shl(emit_il_ctx* ctx) {
    // PEVerify requires the shift count to be int32 regardless of the left operand width.
    emit_op_conv(ctx, "i4");
    fprintf(ctx->output, "    shl\n");
    emit_il_stack_pop(ctx->stack, "shl.rhs");
}

void emit_op_shr(emit_il_ctx* ctx) {
    // PEVerify requires the shift count to be int32 regardless of the left operand width.
    emit_op_conv(ctx, "i4");
    fprintf(ctx->output, "    shr\n");
    emit_il_stack_pop(ctx->stack, "shr.rhs");
}

// --- Arithmetic (unary: pop 1, push 1) ---

void emit_op_neg(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    neg\n");
}

void emit_op_not(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    not\n");
}

// --- Comparison (pop 2, push int32) ---

void emit_op_ceq(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    ceq\n");
    emit_il_stack_pop(ctx->stack, "ceq.rhs");
    emit_il_stack_pop(ctx->stack, "ceq.lhs");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_32bits, "int32");
}

void emit_op_cgt(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    cgt\n");
    emit_il_stack_pop(ctx->stack, "cgt.rhs");
    emit_il_stack_pop(ctx->stack, "cgt.lhs");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_32bits, "int32");
}

void emit_op_clt(emit_il_ctx* ctx) {
    emit_binary_coerce_rhs(ctx);
    fprintf(ctx->output, "    clt\n");
    emit_il_stack_pop(ctx->stack, "clt.rhs");
    emit_il_stack_pop(ctx->stack, "clt.lhs");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_32bits, "int32");
}

// --- Conversion (replace top of stack type) ---

void emit_op_conv(emit_il_ctx* ctx, const char* suffix) {
    fprintf(ctx->output, "    conv.%s\n", suffix);
    il_typeinfo_attributes new_attrs = conv_suffix_to_attrs(suffix);
    if (new_attrs != il_typeinfo_attributes_none) {
        emit_il_stack_replace_top(ctx->stack, new_attrs, suffix);
    }
}

// --- Object model ---

void emit_op_newarr(emit_il_ctx* ctx, const char* element_type) {
    fprintf(ctx->output, "    newarr %s\n", element_type);
    // newarr: pops int32 (length), pushes array reference
    emit_il_stack_pop(ctx->stack, "newarr.length");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_class | il_typeinfo_attributes_array, element_type);
}

void emit_op_newobj(emit_il_ctx* ctx, const char* ctor_signature) {
    fprintf(ctx->output, "    newobj %s\n", ctor_signature);
    // newobj: pop constructor params, push new object reference
    int param_count = count_signature_params(ctor_signature);
    int i;
    for (i = 0; i < param_count; i++) {
        emit_il_stack_pop(ctx->stack, "newobj.arg");
    }
    // Find class name from "instance void ClassName::.ctor(...)"
    int sig_len = (int)strlen(ctor_signature);
    int colon_pos = -1;
    for (i = 0; i < sig_len - 1; i++) {
        if (ctor_signature[i] == ':' && ctor_signature[i + 1] == ':') {
            colon_pos = i;
            break;
        }
    }
    if (colon_pos >= 0) {
        int class_start = 0;
        if (strncmp(ctor_signature, "instance ", 9) == 0) class_start = 9;
        if (class_start + 5 <= sig_len &&
            ctor_signature[class_start] == 'v' && ctor_signature[class_start+1] == 'o' &&
            ctor_signature[class_start+2] == 'i' && ctor_signature[class_start+3] == 'd' &&
            ctor_signature[class_start+4] == ' ') class_start += 5;
        int class_len = colon_pos - class_start;
        char class_name[128] = {0};
        if (class_len > 0 && class_len < (int)sizeof(class_name)) {
            snprintf(class_name, sizeof(class_name), "%.*s", class_len, ctor_signature + class_start);
            emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_class, class_name);
        } else {
            emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_class, "<?newobj>");
        }
    } else {
        emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_class, "<?newobj>");
    }
}

void emit_op_castclass(emit_il_ctx* ctx, const char* type_name) {
    fprintf(ctx->output, "    castclass %s\n", type_name);
}

void emit_op_box(emit_il_ctx* ctx, const char* type_name) {
    fprintf(ctx->output, "    box %s\n", type_name);
    // box: pops value, pushes object reference
    emit_il_stack_pop(ctx->stack, "box.value");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_class, "object");
}

void emit_op_unbox_any(emit_il_ctx* ctx, const char* type_name) {
    fprintf(ctx->output, "    unbox.any %s\n", type_name);
    // unbox.any: pops object, pushes unboxed value
    emit_il_stack_pop(ctx->stack, "unbox.value");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_class, type_name);
}

void emit_op_ldftn(emit_il_ctx* ctx, const char* signature) {
    fprintf(ctx->output, "    ldftn %s\n", signature);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_native_int, "native int");
}

void emit_op_callvirt(emit_il_ctx* ctx, const char* signature) {
    fprintf(ctx->output, "    callvirt %s\n", signature);
    // callvirt always consumes an instance reference even if the signature text omits "instance".
    emit_call_stack_update(ctx, signature, 1);
}

void emit_op_call(emit_il_ctx* ctx, const char* signature) {
    fprintf(ctx->output, "    call %s\n", signature);
    emit_call_stack_update(ctx, signature, 0);
}

// --- Array ---

void emit_op_ldlen(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    ldlen\n");
    fprintf(ctx->output, "    conv.i4\n");
    // ldlen returns native uint; always narrow to int32 for indexing/comparison
    emit_il_stack_pop(ctx->stack, "ldlen.array");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_32bits, "int32");
}

void emit_op_ldelem_ref(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    ldelem.ref\n");
    emit_il_stack_pop(ctx->stack, "ldelem.ref.index");
}

void emit_op_stelem_ref(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    stelem.ref\n");
    emit_il_stack_pop(ctx->stack, "stelem.ref.value");
    emit_il_stack_pop(ctx->stack, "stelem.ref.index");
    emit_il_stack_pop(ctx->stack, "stelem.ref.array");
}

void emit_op_ldelem(emit_il_ctx* ctx, const char* suffix) {
    fprintf(ctx->output, "    ldelem.%s\n", suffix);
    // ldelem pops array + index, pushes element value
    emit_il_stack_pop(ctx->stack, "ldelem.index");
    emit_il_stack_pop(ctx->stack, "ldelem.array");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, suffix);
}

void emit_op_stelem(emit_il_ctx* ctx, const char* suffix) {
    fprintf(ctx->output, "    stelem.%s\n", suffix);
    emit_il_stack_pop(ctx->stack, "stelem.value");
    emit_il_stack_pop(ctx->stack, "stelem.index");
    emit_il_stack_pop(ctx->stack, "stelem.array");
}

void emit_op_ldelema(emit_il_ctx* ctx, const char* type_name) {
    fprintf(ctx->output, "    ldelema %s\n", type_name);
    // ldelema pops array + index, pushes managed pointer to element
    emit_il_stack_pop(ctx->stack, "ldelema.index");
    emit_il_stack_pop(ctx->stack, "ldelema.array");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, type_name);
}

// --- Indirect load/store ---

void emit_op_ldind(emit_il_ctx* ctx, const char* suffix) {
    fprintf(ctx->output, "    ldind.%s\n", suffix);
    // ldind pops the address, pushes the loaded value
    emit_il_stack_pop(ctx->stack, "ldind.addr");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, suffix);
}

void emit_op_stind(emit_il_ctx* ctx, const char* suffix) {
    fprintf(ctx->output, "    stind.%s\n", suffix);
    emit_il_stack_pop(ctx->stack, "stind.value");
    emit_il_stack_pop(ctx->stack, "stind.addr");
}

// --- Volatile prefix ---

void emit_op_volatile(emit_il_ctx* ctx) {
    fprintf(ctx->output, "    volatile.\n");
}

// --- Local/arg/field (raw access, not through emit_il_load/emit_il_store) ---

void emit_op_ldloc(emit_il_ctx* ctx, const char* name) {
    // Raw loads do not know the semantic type; callers may replace/coerce the stack entry.
    fprintf(ctx->output, "    ldloc %s\n", name);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, name);
}

void emit_op_ldloca(emit_il_ctx* ctx, const char* name) {
    fprintf(ctx->output, "    ldloca %s\n", name);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, name);
}

void emit_op_stloc(emit_il_ctx* ctx, const char* name) {
    fprintf(ctx->output, "    stloc %s\n", name);
    emit_il_stack_pop(ctx->stack, "stloc");
}

void emit_op_ldarg(emit_il_ctx* ctx, const char* name) {
    fprintf(ctx->output, "    ldarg %s\n", name);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, name);
}

void emit_op_ldarga(emit_il_ctx* ctx, const char* name) {
    fprintf(ctx->output, "    ldarga %s\n", name);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, name);
}

void emit_op_starg(emit_il_ctx* ctx, const char* name) {
    fprintf(ctx->output, "    starg %s\n", name);
    emit_il_stack_pop(ctx->stack, "starg");
}

void emit_op_ldfld(emit_il_ctx* ctx, const char* field_spec) {
    fprintf(ctx->output, "    ldfld %s\n", field_spec);
    // ldfld: pops object reference, pushes field value
    emit_il_stack_pop(ctx->stack, "ldfld.object");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, field_spec);
}

void emit_op_stfld(emit_il_ctx* ctx, const char* field_spec) {
    fprintf(ctx->output, "    stfld %s\n", field_spec);
    emit_il_stack_pop(ctx->stack, "stfld.value");
    emit_il_stack_pop(ctx->stack, "stfld.object");
}

void emit_op_ldsfld(emit_il_ctx* ctx, const char* field_spec) {
    fprintf(ctx->output, "    ldsfld %s\n", field_spec);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, field_spec);
}

void emit_op_stsfld(emit_il_ctx* ctx, const char* field_spec) {
    fprintf(ctx->output, "    stsfld %s\n", field_spec);
    emit_il_stack_pop(ctx->stack, "stsfld");
}

void emit_op_ldflda(emit_il_ctx* ctx, const char* field_spec) {
    fprintf(ctx->output, "    ldflda %s\n", field_spec);
    // pops object ref, pushes managed pointer to field
    emit_il_stack_pop(ctx->stack, "ldflda.object");
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, field_spec);
}

void emit_op_ldsflda(emit_il_ctx* ctx, const char* field_spec) {
    fprintf(ctx->output, "    ldsflda %s\n", field_spec);
    emit_il_stack_push_attrs(ctx->stack, il_typeinfo_attributes_none, field_spec);
}
