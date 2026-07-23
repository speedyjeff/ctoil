#pragma once
#include <stddef.h>

// Growable pointer array.  Element ownership is deliberately caller-defined.
typedef struct list_struct {
	int length;
	int capacity;
	void** values;
	int internal_capacity_increment;
} list;

// Creation and destruction
list* list_create(int initial_capacity);
void list_destroy(list* lst);

// Modification - returns 0 on success, -1 on error
int list_add(list* lst, void* value);
int list_remove(list* lst, int index);

// Access (const-correct)
void* list_get(const list* lst, int index);
int list_length(const list* lst);
