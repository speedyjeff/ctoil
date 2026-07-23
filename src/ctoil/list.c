// emit_il:file validate
#include <stdlib.h>
#include <limits.h>
#include "malloc_tracked.h"

#include "list.h"

// Minimal owning-array helper.  The list owns only the values buffer; callers own
// the pointed-to elements and must destroy them before list_destroy().

list* list_create(int initial_capacity) {
	list* lst = (list*)malloc(sizeof(list));
	if (lst == NULL) return NULL;
	
	if (initial_capacity <= 0) {
		initial_capacity = 2; // default capacity
	}
	
	lst->internal_capacity_increment = initial_capacity;
	lst->values = (void**)malloc(sizeof(void*) * initial_capacity);
	if (lst->values == NULL) {
		list_destroy(lst);
		return NULL;
	}
	
	lst->length = 0;
	lst->capacity = initial_capacity;
	return lst;
}

void list_destroy(list* lst) {
	if (lst == NULL) return;
	if (lst->values != NULL) {
		free(lst->values);
	}
	free(lst);
}

int list_add(list* lst, void* value) {
	if (lst == NULL) return -1;
	
	if (lst->length >= lst->capacity) {
		// Use exponential growth for better performance
		int new_capacity = lst->capacity * 2;
		
		// Check for integer overflow
		if (new_capacity < lst->capacity) {
			// Overflow occurred, try smaller increment
			new_capacity = lst->capacity + lst->internal_capacity_increment;
			if (new_capacity < lst->capacity) {
				return -1; // Still overflowed, can't grow
			}
		}
		
		// Check for size overflow in allocation
		if (new_capacity > INT_MAX / (int)sizeof(void*)) {
			return -1; // Would overflow in allocation
		}
		
		void** new_values = (void**)realloc(lst->values, sizeof(void*) * new_capacity);
		if (new_values == NULL) {
			return -1; // Allocation failed
		}
		
		lst->values = new_values;
		lst->capacity = new_capacity;
	}
	
	lst->values[lst->length++] = value;
	return 0; // Success
}

int list_remove(list* lst, int index) {
	if (lst == NULL || index < 0 || index >= lst->length) {
		return -1; // Invalid parameters
	}
	
	// Shift elements left
	for (int i = index; i < lst->length - 1; i++) {
		lst->values[i] = lst->values[i + 1];
	}
	
	lst->length--;
	return 0; // Success
}

void* list_get(const list* lst, int index) {
	if (lst == NULL || index < 0 || index >= lst->length) {
		return NULL;
	}
	return lst->values[index];
}

int list_length(const list* lst) {
	if (lst == NULL) return 0;
	return lst->length;
}
