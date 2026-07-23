#include <stdio.h>
#include <string.h>

// emit_il:file validate
// run: exit 0
// run: stdout "scan=0 last=7 tok=alpha\n"
// run: stderr ""

int main() {
	char text[32];
	char* context = NULL;
	char* token = NULL;
	const char* last = strrchr("path/to/file", '/');
	int scan = strncmp("prefix-value", "prefix-other", 7);

	strcpy_s(text, 32, "alpha,beta");
	token = strtok_s(text, ",", context);
	int last_index = last != NULL ? (int)(last - "path/to/file") : -1;

	printf("scan=%d last=%d tok=%s\n", scan, last_index, token);
	if (scan != 0 || last_index != 7 || strcmp(token, "alpha") != 0) {
		return 1;
	}
	return 0;
}
