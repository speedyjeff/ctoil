#include "standard_lib.h"
#include <stdio.h>
#include "string.h"
#include "..\..\malloc_tracked.h"

typedef struct standard_lib_entry_struct {
    standard_lib_function function_id;
    const char* name;
    const char* return_type;
    const char* param1_name;
    const char* param1_type;
    const char* param2_name;
    const char* param2_type;
    int has_varargs;
} standard_lib_entry;

// Small synthetic declaration table for C built-ins that are not parsed from a header.
static const standard_lib_entry standard_lib_entries[standard_lib_function_count] = {
    { standard_lib_function_sizeof, "sizeof", "size_t", "ptr", "void*", NULL, NULL, 0 },
    { standard_lib_function_malloc, "malloc", "void*", "size", "size_t", NULL, NULL, 0 },
    { standard_lib_function_free, "free", "void", "ptr", "void*", NULL, NULL, 0 },
    { standard_lib_function_realloc, "realloc", "void*", "ptr", "void*", "size", "size_t", 0 },
    { standard_lib_function_format_varargs, "printf", "int", "format", "char*", NULL, NULL, 1 },
    { standard_lib_function_va_start, "va_start", "void", "args", "va_list", NULL, NULL, 0 },
    { standard_lib_function_va_arg, "va_arg", "int", "args", "va_list", NULL, NULL, 0 },
    { standard_lib_function_va_end, "va_end", "void", "args", "va_list", NULL, NULL, 0 },
    { standard_lib_function_va_copy, "va_copy", "void", "dest", "va_list", NULL, NULL, 0 },
};

static const standard_lib_entry* standard_lib_get_entry(standard_lib_function function_id) {
    if (function_id < 0 || function_id >= standard_lib_function_count) {
        return NULL;
    }

    return &standard_lib_entries[function_id];
}

static int add_function_param(function_def* function, const char* param_name, const char* param_type) {
    variable_def* param = NULL;
    variable_collection* params = NULL;

    if (function == NULL || param_name == NULL || param_type == NULL) {
        return 0;
    }

    param = variable_def_create();
    if (param == NULL) {
        return 0;
    }

    param->name = (char*)malloc(strlen(param_name) + 1);
    if (param->name == NULL) {
        variable_def_destroy(param);
        return 0;
    }
    strcpy_s(param->name, strlen(param_name) + 1, param_name);

    param->type_name = (char*)malloc(strlen(param_type) + 1);
    if (param->type_name == NULL) {
        variable_def_destroy(param);
        return 0;
    }
    strcpy_s(param->type_name, strlen(param_type) + 1, param_type);

    if (strstr(param->type_name, "*") != NULL) {
        // The synthetic signatures use C spelling, so keep dereference_count in sync.
        param->dereference_count++;
    }

    if (function->parameters == NULL) {
        function->parameters = variable_collection_create();
        if (function->parameters == NULL) {
            variable_def_destroy(param);
            return 0;
        }
    }

    params = function->parameters;
    while (params != NULL && params->next != NULL) {
        params = params->next;
    }

    params->next = variable_collection_create();
    if (params->next == NULL) {
        variable_def_destroy(param);
        return 0;
    }
    if (params->next->variable != NULL) {
        variable_def_destroy(params->next->variable);
    }
    params->next->variable = param;
    return 1;
}

static int add_function_varargs_param(function_def* function) {
    variable_def* param = NULL;
    variable_collection* params = NULL;

    if (function == NULL) {
        return 0;
    }

    param = variable_def_create();
    if (param == NULL) {
        return 0;
    }

    param->kind = variable_kind_varargs;
    // The semanticizer recognizes this sentinel as the boxed managed varargs bundle.
    param->name = (char*)malloc(strlen("__ctoil_varargs") + 1);
    if (param->name == NULL) {
        variable_def_destroy(param);
        return 0;
    }
    strcpy_s(param->name, strlen("__ctoil_varargs") + 1, "__ctoil_varargs");

    if (function->parameters == NULL) {
        function->parameters = variable_collection_create();
        if (function->parameters == NULL) {
            variable_def_destroy(param);
            return 0;
        }
    }

    params = function->parameters;
    while (params != NULL && params->next != NULL) {
        params = params->next;
    }

    params->next = variable_collection_create();
    if (params->next == NULL) {
        variable_def_destroy(param);
        return 0;
    }
    if (params->next->variable != NULL) {
        variable_def_destroy(params->next->variable);
    }
    params->next->variable = param;
    return 1;
}

standard_lib_function standard_lib_lookup_function(const char* name) {
    if (name == NULL) {
        return standard_lib_function_none;
    }

    for (int i = 0; i < standard_lib_function_count; i++) {
        if (strcmp(standard_lib_entries[i].name, name) == 0) {
            return standard_lib_entries[i].function_id;
        }
    }

    return standard_lib_function_none;
}

function_def* standard_lib_create_function(standard_lib_function function_id) {
    const standard_lib_entry* entry = standard_lib_get_entry(function_id);
    function_def* function = NULL;

    if (entry == NULL) {
        return NULL;
    }

    function = function_def_create();
    if (function == NULL) {
        return NULL;
    }

    function->kind = function_kind_definition;

    function->name = (char*)malloc(strlen(entry->name) + 1);
    if (function->name == NULL) {
        function_def_destroy(function);
        return NULL;
    }
    strcpy_s(function->name, strlen(entry->name) + 1, entry->name);

    function->return_type = (char*)malloc(strlen(entry->return_type) + 1);
    if (function->return_type == NULL) {
        function_def_destroy(function);
        return NULL;
    }
    strcpy_s(function->return_type, strlen(entry->return_type) + 1, entry->return_type);

    if (strstr(function->return_type, "*") != NULL) {
        function->return_dereference_count++;
    }

    if (add_function_param(function, entry->param1_name, entry->param1_type) != 1) {
        function_def_destroy(function);
        return NULL;
    }

    if (entry->param2_name != NULL && entry->param2_type != NULL) {
        if (add_function_param(function, entry->param2_name, entry->param2_type) != 1) {
            function_def_destroy(function);
            return NULL;
        }
    }

    if (entry->has_varargs != 0) {
        // Variadic built-ins get one synthetic parameter representing the packed tail arguments.
        if (add_function_varargs_param(function) != 1) {
            function_def_destroy(function);
            return NULL;
        }
    }

    return function;
}

int standard_lib_fill_intrinsic_buffer(
    standard_lib_function function_id,
    const char* target_type_name,
    char* output,
    size_t output_size) {
    if (output == NULL || output_size == 0) {
        return 0;
    }

    // output is already zero-initialized by the caller

    switch (function_id) {
    case standard_lib_function_sizeof:
        if (target_type_name == NULL || target_type_name[0] == '\0') {
            return 0;
        }
        snprintf(
            output,
            output_size,
            "    // sizeof() intrinsic: use the compile-time size of the operand type\n"
            "    ldc.i4 %s\n",
            target_type_name);
        return 1;

    case standard_lib_function_free:
        snprintf(
            output,
            output_size,
            "    // free() intrinsic: evaluate the argument and discard it because managed IL does not release memory explicitly here\n"
            "    pop\n");
        return 1;

    case standard_lib_function_malloc:
        if (target_type_name == NULL || target_type_name[0] == '\0') {
            return 0;
        }
        // This fallback is for known object targets; array/string malloc lowering is handled in emit_il.c.
        snprintf(
            output,
            output_size,
            "    // malloc() intrinsic: the requested byte count was evaluated, and the known target type now emits an inline newobj\n"
            "    pop\n"
            "    newobj instance void %s::.ctor()\n",
            target_type_name);
        return 1;

    default:
        return 0;
    }
}
