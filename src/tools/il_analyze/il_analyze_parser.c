#include "il_analyze_parser.h"
#include "il_analyze_scan.h"
#include "il_analyze_stack.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

int IlAnalyzeFile(const char* path, IlFileStats* stats) {
	FILE* input = NULL;
	char line[2048];
	int in_method = 0;
	int current_method_index = -1;

	if (path == NULL || stats == NULL) {
		return 0;
	}

	IlFileStatsInit(stats, path);

	input = fopen(path, "rb");
	if (input == NULL) {
		printf("failed to open IL file: %s\n", path);
		return 0;
	}

	while (1) {
		int line_index = 0;
		int ch = 0;
		char opcode[64] = { 0 };
		IlInstructionEffect effect;
		int maxstack = 0;

		line[0] = '\0';
		while ((ch = fgetc(input)) != -1) {
			if (ch == '\r') {
				continue;
			}
			if (ch == '\n') {
				break;
			}
			if (line_index + 1 < 2048) {
				line[line_index++] = (char)ch;
			}
		}

		if (line_index == 0 && ch == -1) {
			break;
		}
		line[line_index] = '\0';

		{
			int start = 0;
			int write = 0;
			int length = 0;
			while (line[start] != '\0' && isspace((unsigned char)line[start])) {
				start++;
			}
			if (start > 0) {
				while (line[start] != '\0') {
					line[write++] = line[start++];
				}
				line[write] = '\0';
			}
			length = (int)strlen(line);
			while (length > 0 && isspace((unsigned char)line[length - 1])) {
				line[length - 1] = '\0';
				length--;
			}
		}
		if (line[0] == '\0') {
			continue;
		}

		if (IlStartsWith(line, ".method")) {
			char method_name[IL_ANALYZE_NAME_LENGTH] = { 0 };
			char return_type[IL_ANALYZE_TYPE_LENGTH] = { 0 };
			int open_paren = -1;
			int name_end = -1;
			int name_start = 0;
			int return_end = 0;
			int return_start = 0;
			int line_length = (int)strlen(line);
			int copied = 0;
			int i = 0;

			i = 0;
			for (; i < line_length; i++) {
				if (line[i] == '(') {
					open_paren = i;
					break;
				}
			}

			if (open_paren <= 0) {
				continue;
			}

			name_end = open_paren - 1;
			while (name_end >= 0 && isspace((unsigned char)line[name_end])) {
				name_end--;
			}
			if (name_end < 0) {
				continue;
			}

			name_start = name_end;
			while (name_start > 0 && isspace((unsigned char)line[name_start - 1]) == 0) {
				name_start--;
			}

			while (name_start + copied <= name_end &&
				copied + 1 < IL_ANALYZE_NAME_LENGTH) {
				method_name[copied] = line[name_start + copied];
				copied++;
			}
			method_name[copied] = '\0';

			return_end = name_start;
			while (return_end > 0 && isspace((unsigned char)line[return_end - 1])) {
				return_end--;
			}

			return_start = return_end;
			while (return_start > 0 && isspace((unsigned char)line[return_start - 1]) == 0) {
				return_start--;
			}

			copied = 0;
			while (return_start + copied < return_end &&
				copied + 1 < IL_ANALYZE_TYPE_LENGTH) {
				return_type[copied] = line[return_start + copied];
				copied++;
			}
			return_type[copied] = '\0';

			current_method_index = IlFileStatsAddMethod(stats, method_name, return_type);
			if (current_method_index < 0) {
				printf("too many methods in IL file: %s\n", path);
				fclose(input);
				return 0;
			}
			in_method = 1;
			continue;
		}

		if (in_method == 0 || current_method_index < 0) {
			continue;
		}

		if (IlStartsWith(line, ".maxstack") != 0) {
			int cursor = 9;
			int parsed = 0;
			while (line[cursor] == ' ' || line[cursor] == '\t') {
				cursor++;
			}
			while (line[cursor] >= '0' && line[cursor] <= '9') {
				parsed = (parsed * 10) + (line[cursor] - '0');
				cursor++;
			}
			maxstack = parsed;
			IlMethodStatsSetDeclaredMaxStack(stats, current_method_index, maxstack);
			continue;
		}

		if (IlStartsWith(line, "// unsupported IL fallback") != 0) {
			IlMethodStatsMarkFallback(stats, current_method_index);
			continue;
		}

		if (IlStartsWith(line, "} // end of method ") != 0) {
			IlMethodStatsResetEstimatedStack(stats, current_method_index);
			current_method_index = -1;
			in_method = 0;
			continue;
		}

		{
			int cursor_index = 0;
			int opcode_length = 0;
			int line_end = 0;
			int i = 0;

			while (line[cursor_index] != '\0' && isspace((unsigned char)line[cursor_index])) {
				cursor_index++;
			}

			if (line[cursor_index] == '\0' ||
				line[cursor_index] == '{' ||
				line[cursor_index] == '}' ||
				IlStartsWith(line, "//") ||
				IlStartsWith(line, ".method") ||
				IlStartsWith(line, ".locals") ||
				IlStartsWith(line, ".maxstack") ||
				IlStartsWith(line, ".class") ||
				IlStartsWith(line, ".field") ||
				IlStartsWith(line, ".assembly") ||
				IlStartsWith(line, ".module")) {
				continue;
			}

			line_end = cursor_index;
			while (line[line_end] != '\0') {
				line_end++;
			}
			if (line_end > cursor_index && line[line_end - 1] == ':') {
				continue;
			}

			opcode_length = 0;
			while (line[cursor_index + opcode_length] != '\0' &&
				isspace((unsigned char)line[cursor_index + opcode_length]) == 0) {
				opcode_length++;
			}
			if (opcode_length <= 0) {
				continue;
			}

			if (opcode_length >= 64) {
				opcode_length = 63;
			}
			i = 0;
			for (; i < opcode_length; i++) {
				opcode[i] = line[cursor_index + i];
			}
			opcode[opcode_length] = '\0';
		}

		IlEstimateInstructionEffect(line, opcode, stats->methods[current_method_index].returns_value, &effect);
		IlMethodStatsApplyEffect(stats, current_method_index, &effect);
	}

	fclose(input);
	IlFileStatsFinalize(stats);
	return 1;
}
