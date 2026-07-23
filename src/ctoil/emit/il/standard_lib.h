#pragma once

#include <stddef.h>
#include "..\..\ast.h"

typedef enum standard_lib_function_enum {
    // Intrinsics that the parser/semanticizer treats like declarations even without headers.
    standard_lib_function_sizeof = 0,
    standard_lib_function_malloc = 1,
    standard_lib_function_free = 2,
    standard_lib_function_realloc = 3,
    standard_lib_function_format_varargs = 4,
    standard_lib_function_va_start = 5,
    standard_lib_function_va_arg = 6,
    standard_lib_function_va_end = 7,
    standard_lib_function_va_copy = 8,
    standard_lib_function_count = 9,
    standard_lib_function_none = -1
} standard_lib_function;

function_def* standard_lib_create_function(standard_lib_function function_id);
standard_lib_function standard_lib_lookup_function(const char* name);
int standard_lib_fill_intrinsic_buffer(
    standard_lib_function function_id,
    const char* target_type_name,
    char* output,
    size_t output_size);
