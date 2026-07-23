#pragma once

#include "..\..\semanticizer.h"
#include "il_typeinfo.h"
#include "emit_il_stack.h"
#include <stdio.h>

// Entry points for emitting MSIL from a semanticized translation unit.
int emit_source_il(semanticizer_context* context);
int emit_source_il_to_file(semanticizer_context* context, FILE* output);

// Process-wide emitter options used by CLI commands and tests before emission starts.
void emit_source_il_set_pal_path(const char* path);
const char* emit_source_il_get_pal_path(void);
void emit_source_il_set_strict_unsupported(int enabled);
int emit_source_il_get_strict_unsupported(void);
void emit_source_il_set_object_mode(int enabled);
int emit_source_il_get_object_mode(void);
void emit_source_il_set_module_name(const char* name);
const char* emit_source_il_get_module_name(void);
