#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>

#ifdef _WIN32
#include <malloc.h>

// Debug-only allocation accounting used by tests and the CLI leak check.
// It tracks byte balance, not object ownership graphs.

static int64_t g_malloc_count = 0;
static int g_malloc_logging = 0;

void malloc_tracked_reset(int enable_logging) {
	g_malloc_count = 0;
	g_malloc_logging = enable_logging;
}

int64_t malloc_tracked_get_allocated() {
	return g_malloc_count;
}

void* malloc_tracked(size_t size, const char* file, int line) {
	if (size == 0) {
		// zero allocations still take up space, which messes up tracking
		return NULL; // handle zero allocation
	}

	// simple accounting
	g_malloc_count += size;

	// malloc
	void* alloc = malloc(size);

	// logging
	if (g_malloc_logging) {
		printf("*alloc\t%p\t%s:%d\n", alloc, file, line);
	}

	return alloc;
}

void free_tracked(void* ptr, const char* file, int line) {
	if (ptr == NULL) {
		return;  // free(NULL) is a no-op per C standard
	}

	// simple accounting
	g_malloc_count -= _msize(ptr);

	// logging
	if (g_malloc_logging) {
		printf("*free\t%p\t%s:%d\n", ptr, file, line);
	}
	 
	// free
	free(ptr);
}

void* realloc_tracked(void* ptr, size_t size, const char* file, int line) {
	size_t old_size = 0;
	if (ptr != NULL) {
		old_size = _msize(ptr);
	}

	// realloc
	void* new_ptr = realloc(ptr, size);

	// only update accounting and log after we know the result
	if (new_ptr != NULL) {
		// success: old memory freed, new memory allocated
		g_malloc_count -= old_size;
		g_malloc_count += size;
		if (g_malloc_logging) {
			if (ptr != NULL) {
				printf("*free\t%p\t%s:%d\n", ptr, file, line);
			}
			printf("*alloc\t%p\t%s:%d\n", new_ptr, file, line);
		}
	}
	else if (size == 0 && ptr != NULL) {
		// realloc(ptr, 0) may free ptr (implementation-defined)
		// conservatively assume it was freed
		g_malloc_count -= old_size;
		if (g_malloc_logging) {
			printf("*free\t%p\t%s:%d\n", ptr, file, line);
		}
	}
	// if new_ptr == NULL && size > 0: failure, original ptr unchanged, no logging

	return new_ptr;
}

#else

void malloc_tracked_reset(int enable_logging) { }
int64_t malloc_tracked_get_allocated() { return 0; }
void* malloc_tracked(size_t size, const char* file, int line) { return NULL; }
void free_tracked(void* ptr, const char* file, int line) { }
void* realloc_tracked(void* ptr, size_t size, const char* file, int line) { return NULL; }

#endif
