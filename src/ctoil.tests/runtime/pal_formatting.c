#include <stdio.h>
#include <string.h>

// emit_il:file validate
// run: exit 0
// run: stdout "fmt=n=7 file=word_3\n"
// run: stderr "err=bad\n"

int main() {
	const char* path = "build\\test-output\\runtime_pal_formatting.txt";
	char buffer[64];
	char line[64];
	FILE* fp = NULL;

	snprintf(buffer, 64, "n=%d", 7);
	if (strcmp(buffer, "n=7") != 0) {
		return 1;
	}

	fp = fopen(path, "w");
	if (fp == NULL) {
		return 2;
	}
	fprintf(fp, "%s_%d\n", "word", 3);
	fclose(fp);

	fp = fopen(path, "r");
	if (fp == NULL) {
		return 3;
	}
	if (fgets(line, 64, fp) == NULL) {
		fclose(fp);
		return 4;
	}
	fclose(fp);

	fprintf(stderr, "err=%s\n", "bad");
	printf("fmt=%s file=%s", buffer, line);
	if (strcmp(line, "word_3\n") != 0) {
		return 5;
	}
	return 0;
}
