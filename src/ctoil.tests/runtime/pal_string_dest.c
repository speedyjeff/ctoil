#include <stdio.h>
#include <string.h>

// emit_il:file validate
// run: exit 0
// run: stdout "dest=hello world fmt=value=42\n"
// run: stderr ""

int main() {
	char* dest = "hello";
	char* formatted = "";

	strcat_s(dest, 128, " world");
	sprintf_s(formatted, 128, "value=%d", 42);
	printf("dest=%s fmt=%s\n", dest, formatted);

	if (strcmp(dest, "hello world") != 0) {
		return 1;
	}
	if (strcmp(formatted, "value=42") != 0) {
		return 2;
	}
	return 0;
}
