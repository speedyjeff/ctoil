#include <stdio.h>
#include <string.h>

// emit_il:file validate
// run: exit 0
// run: stdout "file2=BCD tell=2 ch=66 again=66\n"
// run: stderr ""

int main() {
	const char* path = "build\\test-output\\runtime_pal_random_access.txt";
	char buffer[8];
	FILE* fp = fopen(path, "w");
	if (fp == NULL) {
		return 1;
	}
	if (fwrite("ABCDE", 1, 5, fp) != 5) {
		fclose(fp);
		return 2;
	}
	fflush(fp);
	fclose(fp);

	fp = fopen(path, "r");
	if (fp == NULL) {
		return 3;
	}
	if (fseek(fp, 1, 0) != 0) {
		fclose(fp);
		return 4;
	}
	if (fread(buffer, 1, 3, fp) != 3) {
		fclose(fp);
		return 5;
	}
	buffer[3] = '\0';
	if (ftell(fp) != 4) {
		fclose(fp);
		return 6;
	}
	rewind(fp);
	if (fgetc(fp) != 'A') {
		fclose(fp);
		return 7;
	}
	int tell_after_b = 0;
	int ch = fgetc(fp);
	tell_after_b = ftell(fp);
	int pushed = ungetc(ch, fp);
	int again = fgetc(fp);
	fclose(fp);

	printf("file2=%s tell=%d ch=%d again=%d\n", buffer, tell_after_b, pushed, again);
	if (strcmp(buffer, "BCD") != 0 || tell_after_b != 2 || pushed != 'B' || again != 'B') {
		return 8;
	}
	return 0;
}
