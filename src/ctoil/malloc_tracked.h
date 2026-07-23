#pragma once

#include <stdlib.h>
#include <stdint.h>
// track mallocs and frees to ensure balance
// NOTE: This is not thread safe
// The macros replace C allocation calls only in debug builds.

#ifdef _DEBUG
#define malloc(size) malloc_tracked(size, __FILE__, __LINE__)
#define free(ptr) free_tracked(ptr, __FILE__, __LINE__)
#define realloc(ptr, size) realloc_tracked(ptr, size, __FILE__, __LINE__)

void malloc_tracked_reset(int enable_logging);
int64_t malloc_tracked_get_allocated();

void* malloc_tracked(size_t size, const char* file, int line);
void free_tracked(void* ptr, const char* file, int line);
void* realloc_tracked(void* ptr, size_t size, const char* file, int line);

#else
#include <malloc.h>
#endif
