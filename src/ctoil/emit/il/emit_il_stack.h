#pragma once

#include "il_typeinfo.h"

// Shadow stack entry — snapshot of what's on the CIL evaluation stack.
// Does not own the typeinfo; copies key attributes for diagnostics.
typedef struct {
    il_typeinfo_attributes attributes;
    char type_name[128];
} emit_il_stack_entry;

#define EMIT_IL_STACK_MAX 256

typedef struct {
    emit_il_stack_entry entries[EMIT_IL_STACK_MAX];
    int depth;
    // Disabled stacks still allow emit helpers to run without diagnostic side effects.
    int enabled;
    int error_count;
    int warning_count;
    const char* method_name;
} emit_il_stack;

// Lifecycle
void emit_il_stack_init(emit_il_stack* stack, const char* method_name);
void emit_il_stack_reset(emit_il_stack* stack);

// Stack operations
void emit_il_stack_push(emit_il_stack* stack, il_typeinfo* type);
void emit_il_stack_push_attrs(emit_il_stack* stack, il_typeinfo_attributes attrs, const char* type_name);
void emit_il_stack_pop(emit_il_stack* stack, const char* context);
emit_il_stack_entry* emit_il_stack_peek(const emit_il_stack* stack);
emit_il_stack_entry* emit_il_stack_peek_at(const emit_il_stack* stack, int offset);
void emit_il_stack_dup(emit_il_stack* stack);
void emit_il_stack_replace_top(emit_il_stack* stack, il_typeinfo_attributes attrs, const char* type_name);

// Queries
int emit_il_stack_is_empty(const emit_il_stack* stack);
int emit_il_stack_get_depth(const emit_il_stack* stack);

// Validation — logs warnings to stderr, never aborts
void emit_il_stack_expect_depth(emit_il_stack* stack, int expected, const char* context);
void emit_il_stack_expect_empty(emit_il_stack* stack, const char* context);

// Summary — call at method end to report any issues found
void emit_il_stack_report(const emit_il_stack* stack);
