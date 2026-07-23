#include <stdio.h>
#include <string.h>

// emit_il:file validate
// run: exit 0
// run: stdout "file=line one\n"
// run: stderr ""

int main() {
	const char* path = "build\\test-output\\runtime_pal_file.txt";
	char buffer[64];

	FILE* fp = fopen(path, "w");
	if (fp == NULL) {
		return 2;
	}
	fputs("line one\n", fp);
	fclose(fp);

	fp = fopen(path, "r");
	if (fp == NULL) {
		return 3;
	}
	if (fgets(buffer, 64, fp) == NULL) {
		fclose(fp);
		return 4;
	}
	fclose(fp);

	printf("file=%s", buffer);
	if (strcmp(buffer, "line one\n") != 0) {
		return 5;
	}
	return 0;
}
