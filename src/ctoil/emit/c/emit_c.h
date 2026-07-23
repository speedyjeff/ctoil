#pragma once

#include "..\..\semanticizer.h"
#include <stdio.h>

// Emit normalized C from a semanticized translation unit.
int emit_source_c(semanticizer_context* context);
int emit_source_c_to_file(semanticizer_context* context, FILE* output);
