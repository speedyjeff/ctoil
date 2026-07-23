#include <stdio.h>
#include <string.h>

// emit_il:file validate
// run: exit 0
// run: stdout "len=5 chr=2 sub=2 cmp=0\n"
// run: stderr ""

int main() {
	const char* text = "abcde";
	const char* chr = strchr(text, 'c');
	const char* found_substring = strstr(text, "cd");
	int chr_index = chr != NULL ? (int)(chr - text) : -1;
	int sub_index = found_substring != NULL ? (int)(found_substring - text) : -1;
	int cmp = strcmp("same", "same");

	printf("len=%d chr=%d sub=%d cmp=%d\n", (int)strlen(text), chr_index, sub_index, cmp);
	if (strlen(text) != 5 || chr_index != 2 || sub_index != 2 || cmp != 0) {
		return 1;
	}
	return 0;
}
