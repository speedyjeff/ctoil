#include "emit_il_stack.h"
#include <stdio.h>
#include <string.h>

// The shadow stack catches obvious emitter stack-shape mistakes while producing
// IL.  It is intentionally non-fatal so diagnostics never mask the primary
// compile/emission error being investigated.

// Set to 1 to enable verbose per-operation diagnostics
#define EMIT_IL_STACK_VERBOSE 0

void emit_il_stack_init(emit_il_stack* stack, const char* method_name) {
    if (stack == NULL) return;
    memset(stack->entries, 0, sizeof(stack->entries));
    stack->depth = 0;
    stack->enabled = 1;
    stack->error_count = 0;
    stack->warning_count = 0;
    stack->method_name = method_name;
}

void emit_il_stack_reset(emit_il_stack* stack) {
    if (stack == NULL) return;
    // Branch targets merge stack states; reset at hard boundaries instead of pretending to merge.
    stack->depth = 0;
}

void emit_il_stack_push(emit_il_stack* stack, il_typeinfo* type) {
    if (stack == NULL) return;
    if (stack->enabled == 0) return;
    if (type == NULL) {
        // Unknown type still affects stack depth, which is the most important invariant here.
        emit_il_stack_push_attrs(stack, il_typeinfo_attributes_none, "<?>");
        return;
    }
    emit_il_stack_push_attrs(stack, type->attributes, type->use_type_name);
}

void emit_il_stack_push_attrs(emit_il_stack* stack, il_typeinfo_attributes attrs, const char* type_name) {
    if (stack == NULL) return;
    if (stack->enabled == 0) return;
    if (stack->depth >= EMIT_IL_STACK_MAX) {
        stack->error_count++;
#if EMIT_IL_STACK_VERBOSE
        fprintf(stderr, "shadow-stack [%s]: overflow at depth %d pushing '%s'\n",
            stack->method_name ? stack->method_name : "?",
            stack->depth,
            type_name ? type_name : "?");
#endif
        return;
    }
    emit_il_stack_entry* entry = &stack->entries[stack->depth];
    entry->attributes = attrs;
    if (type_name != NULL) {
        strcpy_s(entry->type_name, sizeof(entry->type_name), type_name);
    } else {
        entry->type_name[0] = '\0';
    }
    stack->depth++;
}

void emit_il_stack_pop(emit_il_stack* stack, const char* context) {
    if (stack == NULL) return;
    if (stack->enabled == 0) return;
    if (stack->depth <= 0) {
        stack->error_count++;
#if EMIT_IL_STACK_VERBOSE
        fprintf(stderr, "shadow-stack [%s]: underflow at '%s'\n",
            stack->method_name ? stack->method_name : "?",
            context ? context : "?");
#endif
        return;
    }
    stack->depth--;
}

emit_il_stack_entry* emit_il_stack_peek(const emit_il_stack* stack) {
    if (stack == NULL) return NULL;
    if (stack->enabled == 0) return NULL;
    if (stack->depth <= 0) return NULL;
    return (emit_il_stack_entry*)&stack->entries[stack->depth - 1];
}

emit_il_stack_entry* emit_il_stack_peek_at(const emit_il_stack* stack, int offset) {
    if (stack == NULL) return NULL;
    if (stack->enabled == 0) return NULL;
    int idx = stack->depth - 1 - offset;
    if (idx < 0) return NULL;
    return (emit_il_stack_entry*)&stack->entries[idx];
}

void emit_il_stack_replace_top(emit_il_stack* stack, il_typeinfo_attributes attrs, const char* type_name) {
    if (stack == NULL) return;
    if (stack->enabled == 0) return;
    if (stack->depth <= 0) return;
    // Used by conv.* and other in-place stack transformations that do not change depth.
    emit_il_stack_entry* entry = &stack->entries[stack->depth - 1];
    entry->attributes = attrs;
    if (type_name != NULL) {
        strcpy_s(entry->type_name, sizeof(entry->type_name), type_name);
    } else {
        entry->type_name[0] = '\0';
    }
}

void emit_il_stack_dup(emit_il_stack* stack) {
    if (stack == NULL) return;
    if (stack->enabled == 0) return;
    if (stack->depth <= 0) {
        stack->error_count++;
#if EMIT_IL_STACK_VERBOSE
        fprintf(stderr, "shadow-stack [%s]: dup on empty stack\n",
            stack->method_name ? stack->method_name : "?");
#endif
        return;
    }
    emit_il_stack_entry* top = &stack->entries[stack->depth - 1];
    emit_il_stack_push_attrs(stack, top->attributes, top->type_name);
}

int emit_il_stack_is_empty(const emit_il_stack* stack) {
    if (stack == NULL) return 1;
    return stack->depth == 0;
}

int emit_il_stack_get_depth(const emit_il_stack* stack) {
    if (stack == NULL) return 0;
    return stack->depth;
}

void emit_il_stack_expect_depth(emit_il_stack* stack, int expected, const char* context) {
    if (stack == NULL) return;
    if (stack->enabled == 0) return;
    if (stack->depth != expected) {
        // Record warnings instead of failing immediately; ILASM/PEVerify provide final authority.
        stack->warning_count++;
#if EMIT_IL_STACK_VERBOSE
        fprintf(stderr, "shadow-stack [%s]: expected depth %d but got %d at '%s'\n",
            stack->method_name ? stack->method_name : "?",
            expected,
            stack->depth,
            context ? context : "?");
#endif
    }
}

void emit_il_stack_expect_empty(emit_il_stack* stack, const char* context) {
    emit_il_stack_expect_depth(stack, 0, context);
}

void emit_il_stack_report(const emit_il_stack* stack) {
    if (stack == NULL) return;
    if (stack->enabled == 0) return;
    if (stack->error_count == 0 && stack->warning_count == 0) return;
    fprintf(stderr, "shadow-stack [%s]: %d error(s), %d warning(s), final depth=%d\n",
        stack->method_name ? stack->method_name : "?",
        stack->error_count,
        stack->warning_count,
        stack->depth);
}
