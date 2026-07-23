#pragma once

#include <stdio.h>
#include "emit_il_stack.h"

// Emit context: passed explicitly to all IL instruction wrappers.
typedef struct emit_il_ctx {
    FILE* output;
    emit_il_stack* stack;
    // Enables conservative stack-category coercions in low-level op wrappers.
    int auto_coerce;
} emit_il_ctx;

// Constants and references
void emit_op_dup(emit_il_ctx* ctx);
void emit_op_pop(emit_il_ctx* ctx);
void emit_op_ldnull(emit_il_ctx* ctx);
void emit_op_ldstr(emit_il_ctx* ctx, const char* str);
void emit_op_ldc_i4(emit_il_ctx* ctx, int value);
void emit_op_ldc_i4_raw(emit_il_ctx* ctx, const char* operand);
void emit_op_ldc_i8(emit_il_ctx* ctx, long long value);
void emit_op_ldc_r4(emit_il_ctx* ctx, const char* value_str);
void emit_op_ldc_r8(emit_il_ctx* ctx, const char* value_str);

// Control flow
void emit_op_ret(emit_il_ctx* ctx);
void emit_op_br(emit_il_ctx* ctx, const char* label);
void emit_op_brtrue(emit_il_ctx* ctx, const char* label);
void emit_op_brfalse(emit_il_ctx* ctx, const char* label);
void emit_op_nop(emit_il_ctx* ctx);
void emit_op_throw(emit_il_ctx* ctx);

// Arithmetic (binary: pop 2, push 1); wrappers update the shadow stack as they emit.
void emit_op_add(emit_il_ctx* ctx);
void emit_op_sub(emit_il_ctx* ctx);
void emit_op_mul(emit_il_ctx* ctx);
void emit_op_div(emit_il_ctx* ctx);
void emit_op_rem(emit_il_ctx* ctx);
void emit_op_and(emit_il_ctx* ctx);
void emit_op_or(emit_il_ctx* ctx);
void emit_op_xor(emit_il_ctx* ctx);
void emit_op_shl(emit_il_ctx* ctx);
void emit_op_shr(emit_il_ctx* ctx);

// Arithmetic (unary: pop 1, push 1)
void emit_op_neg(emit_il_ctx* ctx);
void emit_op_not(emit_il_ctx* ctx);

// Comparison (pop 2, push int32)
void emit_op_ceq(emit_il_ctx* ctx);
void emit_op_cgt(emit_il_ctx* ctx);
void emit_op_clt(emit_il_ctx* ctx);

// Conversion (replace top of stack)
void emit_op_conv(emit_il_ctx* ctx, const char* suffix);

// Object model
void emit_op_newarr(emit_il_ctx* ctx, const char* element_type);
void emit_op_newobj(emit_il_ctx* ctx, const char* ctor_signature);
void emit_op_castclass(emit_il_ctx* ctx, const char* type_name);
void emit_op_box(emit_il_ctx* ctx, const char* type_name);
void emit_op_unbox_any(emit_il_ctx* ctx, const char* type_name);
void emit_op_ldftn(emit_il_ctx* ctx, const char* signature);
void emit_op_callvirt(emit_il_ctx* ctx, const char* signature);
void emit_op_call(emit_il_ctx* ctx, const char* signature);

// Array
void emit_op_ldlen(emit_il_ctx* ctx);
void emit_op_ldelem_ref(emit_il_ctx* ctx);
void emit_op_stelem_ref(emit_il_ctx* ctx);
void emit_op_ldelem(emit_il_ctx* ctx, const char* suffix);
void emit_op_stelem(emit_il_ctx* ctx, const char* suffix);
void emit_op_ldelema(emit_il_ctx* ctx, const char* type_name);

// Indirect load/store
void emit_op_ldind(emit_il_ctx* ctx, const char* suffix);
void emit_op_stind(emit_il_ctx* ctx, const char* suffix);

// Volatile prefix
void emit_op_volatile(emit_il_ctx* ctx);

// Local/arg/field (raw — for cases not going through emit_il_load/emit_il_store).
// Raw accessors intentionally do not infer semantic types from names.
void emit_op_ldloc(emit_il_ctx* ctx, const char* name);
void emit_op_ldloca(emit_il_ctx* ctx, const char* name);
void emit_op_stloc(emit_il_ctx* ctx, const char* name);
void emit_op_ldarg(emit_il_ctx* ctx, const char* name);
void emit_op_ldarga(emit_il_ctx* ctx, const char* name);
void emit_op_starg(emit_il_ctx* ctx, const char* name);
void emit_op_ldfld(emit_il_ctx* ctx, const char* field_spec);
void emit_op_ldflda(emit_il_ctx* ctx, const char* field_spec);
void emit_op_stfld(emit_il_ctx* ctx, const char* field_spec);
void emit_op_ldsfld(emit_il_ctx* ctx, const char* field_spec);
void emit_op_ldsflda(emit_il_ctx* ctx, const char* field_spec);
void emit_op_stsfld(emit_il_ctx* ctx, const char* field_spec);
