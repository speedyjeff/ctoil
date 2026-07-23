#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// emit_il:file validate
// run: exit 0
// run: stdout "heap=heap ok copy=abcd\n"
// run: stderr ""

int main() {
	char* heap_text = (char*)malloc(32);
	char copy[16];
	if (heap_text == NULL) {
		return 1;
	}

	strcpy_s(heap_text, 32, "heap");
	strcat_s(heap_text, 32, " ok");
	strncpy_s(copy, 16, "abcdef", 4);
	copy[4] = '\0';

	printf("heap=%s copy=%s\n", heap_text, copy);
	if (strcmp(heap_text, "heap ok") != 0 || strncmp(copy, "abcd", 4) != 0) {
		return 2;
	}
	free(heap_text);
	return 0;
}
