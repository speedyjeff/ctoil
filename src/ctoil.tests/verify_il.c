#include "verify_il.h"
#include "..\ctoil\emit\il\emit_il.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

/*
 * IL validation is driven by source comments in the test files so coverage can
 * be enabled incrementally while the emitter is still incomplete.
 *
 *   emit_il:file validate        opts the file into IL validation (default is skip)
 *   emit_il:file skip            explicitly skips the file (usually redundant)
 *   emit_il:validate|skip        applies only to the next function
 *   emit_il:pattern <text>       expects ordered IL snippets in that method, or
 *                                ordered field/comments in the next type definition
 *   emit_il:expect-fallback      expects the method-level NotSupported fallback, or
 *                                an explicit "not supported" comment in the next type
 *   run: exit <code>             runs an emitted executable and checks exit code
 *   run: stdout <text>           checks exact stdout; supports \n, \r, \t escapes
 *   run: stderr <text>           checks exact stderr; supports \n, \r, \t escapes
 *
 * Examples:
 *   // emit_il:validate
 *   // emit_il:pattern ldc.i4 0x2A
 *   // emit_il:pattern ret
 *   int ILConstantFunction() { return 42; }
 *
 *   // emit_il:validate
 *   // emit_il:pattern ldarg a
 *   // emit_il:pattern ldarg b
 *   // emit_il:pattern add
 *   int ILAddFunction(int a, int b) { return a + b; }
 *
 * Patterns are ordered substring checks, not exact whole-method matches, so
 * they work best with stable opcodes such as ldarg, ldc.i4, add, sub, mul,
 * div, clt, ret, call, and brtrue.
 *
 * The markers are intentionally method-scoped: we always parse the full C AST,
 * but unsupported constructs should only degrade the enclosing method's IL
 * emission instead of blocking the whole file.
 */
typedef enum emit_il_validation_mode_enum {
	emit_il_validation_mode_none = 0,
	emit_il_validation_mode_validate = 1,
	emit_il_validation_mode_skip = 2
} emit_il_validation_mode;

#define MAX_IL_PATTERNS_PER_FUNCTION 16
#define MAX_IL_PATTERN_LENGTH 128
#define MAX_RUNTIME_EXPECTATION_LENGTH 2048

typedef struct emit_il_pattern_expectation_struct {
	int expect_fallback;
	int pattern_count;
	char patterns[MAX_IL_PATTERNS_PER_FUNCTION][MAX_IL_PATTERN_LENGTH];
} emit_il_pattern_expectation;

typedef struct emit_il_runtime_expectation_struct {
	int has_exit_code;
	int exit_code;
	int has_stdout;
	int has_stderr;
	char stdout_text[MAX_RUNTIME_EXPECTATION_LENGTH];
	char stderr_text[MAX_RUNTIME_EXPECTATION_LENGTH];
} emit_il_runtime_expectation;

static char* trim_leading_whitespace(char* text) {
	if (text == NULL) {
		return NULL;
	}
	while (*text != '\0' && isspace((unsigned char)*text)) {
		text++;
	}
	return text;
}

static int change_temp_file_extension(char* path, size_t path_size, const char* extension) {
	char* dot = NULL;
	size_t prefix_length = 0;

	if (path == NULL || extension == NULL || path_size == 0) {
		return 0;
	}

	dot = strrchr(path, '.');
	if (dot == NULL) {
		return 0;
	}

	DeleteFileA(path);
	prefix_length = (size_t)(dot - path);
	return sprintf_s(path + prefix_length, path_size - prefix_length, ".%s", extension) > 0;
}

static int dump_text_file_to_stdout(const char* label, const char* path) {
	FILE* fp = NULL;
	char line[512] = { 0 };

	if (label == NULL || path == NULL) {
		return 0;
	}

	if (fopen_s(&fp, path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	printf("----- %s -----\n", label);
	while (fgets(line, sizeof(line), fp) != NULL) {
		printf("%s", line);
	}
	if (line[0] == '\0' || line[strlen(line) - 1] != '\n') {
		printf("\n");
	}
	printf("----- end %s -----\n", label);
	fclose(fp);
	return 1;
}

static void print_tool_run_result(const char* tool_name, const char* command, DWORD exit_code) {
	if (tool_name == NULL || command == NULL) {
		return;
	}

	printf("    [%s] %s", tool_name, exit_code == 0 ? "ok" : "failed");
	if (exit_code != 0) {
		printf(" (exit %lu)", (unsigned long)exit_code);
	}
	printf("\n");
}

static int append_text_file(FILE* destination, const char* source_path) {
	FILE* source = NULL;
	char buffer[4096];
	size_t bytes_read = 0;

	if (destination == NULL || source_path == NULL || source_path[0] == '\0') {
		return 0;
	}

	if (fopen_s(&source, source_path, "rb") != 0 || source == NULL) {
		return 0;
	}

	while ((bytes_read = fread(buffer, 1, sizeof(buffer), source)) > 0) {
		if (fwrite(buffer, 1, bytes_read, destination) != bytes_read) {
			fclose(source);
			return 0;
		}
	}

	fclose(source);
	return 1;
}

static int text_file_contains(const char* path, const char* needle) {
	FILE* fp = NULL;
	char line[1024] = { 0 };

	if (path == NULL || needle == NULL || needle[0] == '\0') {
		return 0;
	}

	if (fopen_s(&fp, path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	while (fgets(line, sizeof(line), fp) != NULL) {
		if (strstr(line, needle) != NULL) {
			fclose(fp);
			return 1;
		}
	}

	fclose(fp);
	return 0;
}

static int resolve_repo_root_from_source_path(const char* source_path, char* out_root, size_t out_root_size) {
	char full_path[MAX_PATH_LENGTH] = { 0 };
	char* src_marker = NULL;
	DWORD full_path_length = 0;

	if (source_path == NULL || out_root == NULL || out_root_size == 0) {
		return 0;
	}

	out_root[0] = '\0';
	full_path_length = GetFullPathNameA(source_path, (DWORD)sizeof(full_path), full_path, NULL);
	if (full_path_length == 0 || full_path_length >= sizeof(full_path)) {
		return 0;
	}

	src_marker = strstr(full_path, "\\src\\");
	if (src_marker == NULL) {
		return 0;
	}

	return strncpy_s(out_root, out_root_size, full_path, (size_t)(src_marker - full_path)) == 0;
}

static int resolve_pal_path(const char* source_path, char* out_path, size_t out_path_size) {
	char repo_root[MAX_PATH_LENGTH] = { 0 };
	char module_path[MAX_PATH_LENGTH] = { 0 };
	char* repo_marker = NULL;
	DWORD module_length = 0;

	if (out_path == NULL || out_path_size == 0) {
		return 0;
	}

	out_path[0] = '\0';
	if (resolve_repo_root_from_source_path(source_path, repo_root, sizeof(repo_root)) == 1) {
		sprintf_s(out_path, out_path_size, "%s\\src\\PALIL\\il_pal.il", repo_root);
		if (GetFileAttributesA(out_path) != INVALID_FILE_ATTRIBUTES) {
			return 1;
		}
	}

	module_length = GetModuleFileNameA(NULL, module_path, (DWORD)sizeof(module_path));
	if (module_length > 0 && module_length < sizeof(module_path)) {
		repo_marker = strstr(module_path, "\\build\\standalone\\");
		if (repo_marker == NULL) {
			repo_marker = strstr(module_path, "\\src\\ctoil.tests\\");
		}
		if (repo_marker != NULL) {
			repo_marker[0] = '\0';
			sprintf_s(out_path, out_path_size, "%s\\src\\PALIL\\il_pal.il", module_path);
			if (GetFileAttributesA(out_path) != INVALID_FILE_ATTRIBUTES) {
				return 1;
			}
		}
	}

	return 0;
}

static int parse_emit_il_marker(const char* line, emit_il_validation_mode* mode, int* is_file_default) {
	if (line == NULL || mode == NULL || is_file_default == NULL) {
		return 0;
	}

	if (strstr(line, "emit_il:file validate") != NULL) {
		*mode = emit_il_validation_mode_validate;
		*is_file_default = 1;
		return 1;
	}
	if (strstr(line, "emit_il:file skip") != NULL) {
		*mode = emit_il_validation_mode_skip;
		*is_file_default = 1;
		return 1;
	}
	if (strstr(line, "emit_il:validate") != NULL) {
		*mode = emit_il_validation_mode_validate;
		*is_file_default = 0;
		return 1;
	}
	if (strstr(line, "emit_il:skip") != NULL) {
		*mode = emit_il_validation_mode_skip;
		*is_file_default = 0;
		return 1;
	}
	return 0;
}

static void reset_emit_il_pattern_expectation(emit_il_pattern_expectation* expectation) {
	if (expectation == NULL) {
		return;
	}

	expectation->expect_fallback = 0;
	expectation->pattern_count = 0;
	for (int i = 0; i < MAX_IL_PATTERNS_PER_FUNCTION; i++) {
		expectation->patterns[i][0] = '\0';
	}
}

static void reset_emit_il_runtime_expectation(emit_il_runtime_expectation* expectation) {
	if (expectation == NULL) {
		return;
	}

	expectation->has_exit_code = 0;
	expectation->exit_code = 0;
	expectation->has_stdout = 0;
	expectation->has_stderr = 0;
	expectation->stdout_text[0] = '\0';
	expectation->stderr_text[0] = '\0';
}

static int emit_il_runtime_expectation_has_any(const emit_il_runtime_expectation* expectation) {
	if (expectation == NULL) {
		return 0;
	}

	return expectation->has_exit_code != 0 ||
		expectation->has_stdout != 0 ||
		expectation->has_stderr != 0;
}

static void copy_trimmed_marker_text(char* out_text, size_t out_text_size, const char* input) {
	const char* start = input;
	const char* end = NULL;
	size_t length = 0;

	if (out_text == NULL || out_text_size == 0) {
		return;
	}

	out_text[0] = '\0';
	if (input == NULL) {
		return;
	}

	while (*start != '\0' && isspace((unsigned char)*start)) {
		start++;
	}

	end = start + strlen(start);
	while (end > start && isspace((unsigned char)end[-1])) {
		end--;
	}

	length = (size_t)(end - start);
	if (length >= out_text_size) {
		length = out_text_size - 1;
	}

	if (length > 0) {
		memcpy(out_text, start, length);
	}
	out_text[length] = '\0';
}

static void copy_unescaped_marker_text(char* out_text, size_t out_text_size, const char* input) {
	char trimmed[MAX_RUNTIME_EXPECTATION_LENGTH] = { 0 };
	const char* start = NULL;
	const char* end = NULL;
	size_t write_index = 0;

	if (out_text == NULL || out_text_size == 0) {
		return;
	}

	out_text[0] = '\0';
	copy_trimmed_marker_text(trimmed, sizeof(trimmed), input);
	start = trimmed;
	end = trimmed + strlen(trimmed);
	if (end > start && start[0] == '"' && end[-1] == '"') {
		start++;
		end--;
	}

	while (start < end && write_index + 1 < out_text_size) {
		if (*start == '\\' && start + 1 < end) {
			start++;
			if (*start == 'n') {
				out_text[write_index++] = '\n';
			}
			else if (*start == 'r') {
				out_text[write_index++] = '\r';
			}
			else if (*start == 't') {
				out_text[write_index++] = '\t';
			}
			else {
				out_text[write_index++] = *start;
			}
			start++;
			continue;
		}

		out_text[write_index++] = *start;
		start++;
	}

	out_text[write_index] = '\0';
}

static int parse_emit_il_pattern_text(const char* line, char* out_pattern, size_t out_pattern_size) {
	const char* marker = NULL;

	if (line == NULL || out_pattern == NULL || out_pattern_size == 0) {
		return 0;
	}

	marker = strstr(line, "emit_il:pattern");
	if (marker == NULL) {
		out_pattern[0] = '\0';
		return 0;
	}

	marker += strlen("emit_il:pattern");
	copy_trimmed_marker_text(out_pattern, out_pattern_size, marker);
	return out_pattern[0] != '\0';
}

static int parse_emit_il_expect_fallback(const char* line) {
	if (line == NULL) {
		return 0;
	}

	return strstr(line, "emit_il:expect-fallback") != NULL ||
		strstr(line, "emit_il:fallback") != NULL;
}

static int signature_contains_identifier(const char* signature, const char* name, int require_open_paren) {
	const char* match = NULL;
	size_t name_length = 0;

	if (signature == NULL || name == NULL || name[0] == '\0') {
		return 0;
	}

	name_length = strlen(name);
	match = strstr(signature, name);
	while (match != NULL) {
		char previous = match == signature ? '\0' : match[-1];
		const char* after = match + name_length;
		char next_char = *after;

		if ((isalnum((unsigned char)previous) == 0 && previous != '_')) {
			if (require_open_paren != 0) {
				while (*after != '\0' && isspace((unsigned char)*after)) {
					after++;
				}
				if (*after == '(') {
					return 1;
				}
			}
			else if (next_char == '\0' || isspace((unsigned char)next_char) ||
				next_char == '{' || next_char == ';' || next_char == ',' ||
				next_char == '[' || next_char == ')' || next_char == ':') {
				return 1;
			}
		}

		match = strstr(match + 1, name);
	}

	return 0;
}

static int signature_matches_function(const char* signature, function_def* function) {
	if (signature == NULL || function == NULL || function->name == NULL) {
		return 0;
	}
	if ((function->kind & function_kind_with_body) == 0) {
		return 0;
	}

	return signature_contains_identifier(signature, function->name, 1);
}

static int get_type_primary_name(type_def* type, char* out_name, size_t out_name_size) {
	variable_collection* cursor = NULL;

	if (out_name == NULL || out_name_size == 0) {
		return 0;
	}

	out_name[0] = '\0';
	if (type == NULL) {
		return 0;
	}

	if (type->full_name != NULL && type->full_name[0] != '\0') {
		const char* start = type->full_name + strlen(type->full_name);
		while (start > type->full_name &&
			(isalnum((unsigned char)start[-1]) != 0 || start[-1] == '_')) {
			start--;
		}
		if (*start != '\0' &&
			strcmp(start, "struct") != 0 &&
			strcmp(start, "union") != 0 &&
			strcmp(start, "enum") != 0) {
			strcpy_s(out_name, out_name_size, start);
			return 1;
		}
	}

	cursor = type->names;
	while (cursor != NULL) {
		if (cursor->variable != NULL &&
			cursor->variable->name != NULL &&
			cursor->variable->name[0] != '\0') {
			strcpy_s(out_name, out_name_size, cursor->variable->name);
			return 1;
		}
		cursor = cursor->next;
	}

	return 0;
}

static int signature_matches_type(const char* signature, type_def* type) {
	char type_name[128] = { 0 };
	variable_collection* cursor = NULL;

	if (signature == NULL || type == NULL) {
		return 0;
	}

	if (get_type_primary_name(type, type_name, sizeof(type_name)) == 1 &&
		signature_contains_identifier(signature, type_name, 0) == 1) {
		return 1;
	}

	cursor = type->names;
	while (cursor != NULL) {
		if (cursor->variable != NULL &&
			cursor->variable->name != NULL &&
			signature_contains_identifier(signature, cursor->variable->name, 0) == 1) {
			return 1;
		}
		cursor = cursor->next;
	}

	return 0;
}

static int signature_looks_like_type_definition(const char* signature) {
	const char* cursor = trim_leading_whitespace((char*)signature);

	if (cursor == NULL) {
		return 0;
	}

	return strncmp(cursor, "typedef", 7) == 0 ||
		strncmp(cursor, "struct", 6) == 0 ||
		strncmp(cursor, "union", 5) == 0 ||
		strncmp(cursor, "enum", 4) == 0;
}

static int collect_emit_il_function_modes(
	const char* path,
	semanticizer_context* context,
	emit_il_validation_mode* modes,
	int mode_count) {
	FILE* fp = NULL;
	char buffer[512];
	char signature_buffer[2048] = { 0 };
	emit_il_validation_mode default_mode = emit_il_validation_mode_skip;
	emit_il_validation_mode pending_mode = emit_il_validation_mode_none;

	if (path == NULL || context == NULL || modes == NULL || mode_count < 0) {
		return 0;
	}

	for (int i = 0; i < mode_count; i++) {
		modes[i] = emit_il_validation_mode_none;
	}

	if (fopen_s(&fp, path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	while (fgets(buffer, sizeof(buffer), fp) != NULL) {
		emit_il_validation_mode marker_mode = emit_il_validation_mode_none;
		int is_file_default = 0;
		char* cursor = trim_leading_whitespace(buffer);
		size_t signature_length = 0;

		if (cursor == NULL || cursor[0] == '\0') {
			continue;
		}

		if ((strncmp(cursor, "//", 2) == 0 || strncmp(cursor, "/*", 2) == 0) &&
			parse_emit_il_marker(cursor, &marker_mode, &is_file_default) == 1) {
			if (is_file_default == 1) {
				default_mode = marker_mode;
			}
			else {
				pending_mode = marker_mode;
			}
			continue;
		}

		if (cursor[0] == '\0' || cursor[0] == '#' ||
			strncmp(cursor, "//", 2) == 0 || strncmp(cursor, "/*", 2) == 0) {
			continue;
		}

		if (pending_mode == emit_il_validation_mode_none) {
			continue;
		}

		signature_length = strlen(signature_buffer);
		if (signature_length + strlen(cursor) + 2 < sizeof(signature_buffer)) {
			strcpy_s(signature_buffer + signature_length, sizeof(signature_buffer) - signature_length, cursor);
		}

		if (strchr(cursor, '{') != NULL || strchr(cursor, ';') != NULL) {
			for (int i = 0; i < mode_count; i++) {
				function_def* function = (function_def*)list_get(context->all_functions, i);
				if (signature_matches_function(signature_buffer, function) == 1) {
					modes[i] = pending_mode;
					break;
				}
			}
			signature_buffer[0] = '\0';
			pending_mode = emit_il_validation_mode_none;
		}
	}

	fclose(fp);
	for (int i = 0; i < mode_count; i++) {
		if (modes[i] == emit_il_validation_mode_none) {
			modes[i] = default_mode;
		}
	}
	return 1;
}

static int collect_emit_il_pattern_expectations(
	const char* path,
	semanticizer_context* context,
	emit_il_pattern_expectation* expectations,
	int expectation_count) {
	FILE* fp = NULL;
	char buffer[512];
	char signature_buffer[2048] = { 0 };
	emit_il_pattern_expectation pending_expectation;

	if (path == NULL || context == NULL || expectations == NULL || expectation_count < 0) {
		return 0;
	}

	for (int i = 0; i < expectation_count; i++) {
		reset_emit_il_pattern_expectation(&expectations[i]);
	}
	reset_emit_il_pattern_expectation(&pending_expectation);

	if (fopen_s(&fp, path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	while (fgets(buffer, sizeof(buffer), fp) != NULL) {
		char pattern[MAX_IL_PATTERN_LENGTH] = { 0 };
		char* cursor = trim_leading_whitespace(buffer);
		size_t signature_length = 0;

		if (cursor == NULL || cursor[0] == '\0') {
			continue;
		}

		if (strncmp(cursor, "//", 2) == 0 || strncmp(cursor, "/*", 2) == 0) {
			if (parse_emit_il_pattern_text(cursor, pattern, sizeof(pattern)) == 1) {
				if (pending_expectation.pattern_count < MAX_IL_PATTERNS_PER_FUNCTION) {
					strcpy_s(
						pending_expectation.patterns[pending_expectation.pattern_count],
						sizeof(pending_expectation.patterns[pending_expectation.pattern_count]),
						pattern);
					pending_expectation.pattern_count++;
				}
			}
			if (parse_emit_il_expect_fallback(cursor) == 1) {
				pending_expectation.expect_fallback = 1;
			}
			continue;
		}

		if (cursor[0] == '#' ||
			(pending_expectation.pattern_count == 0 && pending_expectation.expect_fallback == 0)) {
			continue;
		}

		signature_length = strlen(signature_buffer);
		if (signature_length + strlen(cursor) + 2 < sizeof(signature_buffer)) {
			strcpy_s(signature_buffer + signature_length, sizeof(signature_buffer) - signature_length, cursor);
		}

		if (strchr(cursor, '{') != NULL || strchr(cursor, ';') != NULL) {
			for (int i = 0; i < expectation_count; i++) {
				function_def* function = (function_def*)list_get(context->all_functions, i);
				if (signature_matches_function(signature_buffer, function) == 1) {
					expectations[i] = pending_expectation;
					break;
				}
			}

			signature_buffer[0] = '\0';
			reset_emit_il_pattern_expectation(&pending_expectation);
		}
	}

	fclose(fp);
	return 1;
}

static int collect_emit_il_type_expectations(
	const char* path,
	semanticizer_context* context,
	emit_il_pattern_expectation* expectations,
	int expectation_count) {
	FILE* fp = NULL;
	char buffer[512];
	char signature_buffer[2048] = { 0 };
	emit_il_pattern_expectation pending_expectation;

	if (path == NULL || context == NULL || expectations == NULL || expectation_count < 0) {
		return 0;
	}

	for (int i = 0; i < expectation_count; i++) {
		reset_emit_il_pattern_expectation(&expectations[i]);
	}
	reset_emit_il_pattern_expectation(&pending_expectation);

	if (fopen_s(&fp, path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	while (fgets(buffer, sizeof(buffer), fp) != NULL) {
		char pattern[MAX_IL_PATTERN_LENGTH] = { 0 };
		char* cursor = trim_leading_whitespace(buffer);
		size_t signature_length = 0;

		if (cursor == NULL || cursor[0] == '\0') {
			continue;
		}

		if (strncmp(cursor, "//", 2) == 0 || strncmp(cursor, "/*", 2) == 0) {
			if (parse_emit_il_pattern_text(cursor, pattern, sizeof(pattern)) == 1) {
				if (pending_expectation.pattern_count < MAX_IL_PATTERNS_PER_FUNCTION) {
					strcpy_s(
						pending_expectation.patterns[pending_expectation.pattern_count],
						sizeof(pending_expectation.patterns[pending_expectation.pattern_count]),
						pattern);
					pending_expectation.pattern_count++;
				}
			}
			if (parse_emit_il_expect_fallback(cursor) == 1) {
				pending_expectation.expect_fallback = 1;
			}
			continue;
		}

		if (cursor[0] == '#' ||
			(pending_expectation.pattern_count == 0 && pending_expectation.expect_fallback == 0)) {
			continue;
		}

		signature_length = strlen(signature_buffer);
		if (signature_length + strlen(cursor) + 2 < sizeof(signature_buffer)) {
			strcpy_s(signature_buffer + signature_length, sizeof(signature_buffer) - signature_length, cursor);
		}

		if (strchr(cursor, '{') != NULL || strchr(cursor, ';') != NULL) {
			if (signature_looks_like_type_definition(signature_buffer) == 1) {
				for (int i = 0; i < expectation_count; i++) {
					type_def* type = (type_def*)list_get(context->all_types, i);
					if (signature_matches_type(signature_buffer, type) == 1) {
						expectations[i] = pending_expectation;
						break;
					}
				}
			}

			signature_buffer[0] = '\0';
			reset_emit_il_pattern_expectation(&pending_expectation);
		}
	}

	fclose(fp);
	return 1;
}

static int parse_emit_il_runtime_marker(const char* line, emit_il_runtime_expectation* expectation) {
	const char* marker = NULL;
	const char* cursor = NULL;

	if (line == NULL || expectation == NULL) {
		return 0;
	}

	marker = strstr(line, "run:");
	if (marker == NULL) {
		return 0;
	}

	cursor = trim_leading_whitespace((char*)(marker + strlen("run:")));
	if (strncmp(cursor, "exit", 4) == 0 && isspace((unsigned char)cursor[4])) {
		cursor = trim_leading_whitespace((char*)(cursor + 4));
		expectation->has_exit_code = 1;
		expectation->exit_code = atoi(cursor);
		return 1;
	}

	if (strncmp(cursor, "stdout", 6) == 0 && isspace((unsigned char)cursor[6])) {
		cursor = trim_leading_whitespace((char*)(cursor + 6));
		expectation->has_stdout = 1;
		copy_unescaped_marker_text(expectation->stdout_text, sizeof(expectation->stdout_text), cursor);
		return 1;
	}

	if (strncmp(cursor, "stderr", 6) == 0 && isspace((unsigned char)cursor[6])) {
		cursor = trim_leading_whitespace((char*)(cursor + 6));
		expectation->has_stderr = 1;
		copy_unescaped_marker_text(expectation->stderr_text, sizeof(expectation->stderr_text), cursor);
		return 1;
	}

	return 0;
}

static int collect_emit_il_runtime_expectation(const char* path, emit_il_runtime_expectation* expectation) {
	FILE* fp = NULL;
	char buffer[1024];

	if (path == NULL || expectation == NULL) {
		return 0;
	}

	reset_emit_il_runtime_expectation(expectation);
	if (fopen_s(&fp, path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	while (fgets(buffer, sizeof(buffer), fp) != NULL) {
		char* cursor = trim_leading_whitespace(buffer);
		if (cursor == NULL) {
			continue;
		}

		if (strncmp(cursor, "//", 2) == 0 || strncmp(cursor, "/*", 2) == 0) {
			parse_emit_il_runtime_marker(cursor, expectation);
		}
	}

	fclose(fp);
	return 1;
}

static int find_ilasm_path(char* out_path, size_t out_path_size) {
	char windows_path[MAX_PATH_LENGTH] = { 0 };
	char candidate_path[MAX_PATH_LENGTH] = { 0 };
	DWORD result = 0;

	if (out_path == NULL || out_path_size == 0) {
		return 0;
	}

	result = GetEnvironmentVariableA("WINDIR", windows_path, (DWORD)sizeof(windows_path));
	if (result > 0 && result < sizeof(windows_path)) {
		sprintf_s(candidate_path, sizeof(candidate_path), "%s\\Microsoft.NET\\Framework64\\v4.0.30319\\ilasm.exe", windows_path);
		if (GetFileAttributesA(candidate_path) != INVALID_FILE_ATTRIBUTES) {
			strcpy_s(out_path, out_path_size, candidate_path);
			return 1;
		}

		sprintf_s(candidate_path, sizeof(candidate_path), "%s\\Microsoft.NET\\Framework\\v4.0.30319\\ilasm.exe", windows_path);
		if (GetFileAttributesA(candidate_path) != INVALID_FILE_ATTRIBUTES) {
			strcpy_s(out_path, out_path_size, candidate_path);
			return 1;
		}
	}

	result = SearchPathA(NULL, "ilasm.exe", NULL, (DWORD)out_path_size, out_path, NULL);
	return result > 0 && result < out_path_size;
}

static int find_peverify_path(char* out_path, size_t out_path_size) {
	char windows_path[MAX_PATH_LENGTH] = { 0 };
	char program_files_path[MAX_PATH_LENGTH] = { 0 };
	char candidate_path[MAX_PATH_LENGTH] = { 0 };
	DWORD result = 0;

	if (out_path == NULL || out_path_size == 0) {
		return 0;
	}

	result = SearchPathA(NULL, "peverify.exe", NULL, (DWORD)out_path_size, out_path, NULL);
	if (result > 0 && result < out_path_size) {
		return 1;
	}

	result = GetEnvironmentVariableA("ProgramFiles(x86)", program_files_path, (DWORD)sizeof(program_files_path));
	if (result > 0 && result < sizeof(program_files_path)) {
		sprintf_s(candidate_path, sizeof(candidate_path), "%s\\Microsoft SDKs\\Windows\\v10.0A\\bin\\NETFX 4.8.1 Tools\\x64\\PEVerify.exe", program_files_path);
		if (GetFileAttributesA(candidate_path) != INVALID_FILE_ATTRIBUTES) {
			strcpy_s(out_path, out_path_size, candidate_path);
			return 1;
		}
	}

	result = GetEnvironmentVariableA("WINDIR", windows_path, (DWORD)sizeof(windows_path));
	if (result > 0 && result < sizeof(windows_path)) {
		sprintf_s(candidate_path, sizeof(candidate_path), "%s\\Microsoft.NET\\Framework64\\v4.0.30319\\peverify.exe", windows_path);
		if (GetFileAttributesA(candidate_path) != INVALID_FILE_ATTRIBUTES) {
			strcpy_s(out_path, out_path_size, candidate_path);
			return 1;
		}

		sprintf_s(candidate_path, sizeof(candidate_path), "%s\\Microsoft.NET\\Framework\\v4.0.30319\\peverify.exe", windows_path);
		if (GetFileAttributesA(candidate_path) != INVALID_FILE_ATTRIBUTES) {
			strcpy_s(out_path, out_path_size, candidate_path);
			return 1;
		}
	}

	return 0;
}

static int run_process_and_capture_output(const char* command, const char* log_path, DWORD* exit_code) {
	SECURITY_ATTRIBUTES security_attributes = { 0 };
	STARTUPINFOA startup_info = { 0 };
	PROCESS_INFORMATION process_info = { 0 };
	HANDLE log_handle = INVALID_HANDLE_VALUE;
	char mutable_command[4096] = { 0 };
	DWORD process_exit_code = 0;

	if (command == NULL || log_path == NULL) {
		return 0;
	}

	security_attributes.nLength = sizeof(security_attributes);
	security_attributes.bInheritHandle = TRUE;

	log_handle = CreateFileA(
		log_path,
		GENERIC_WRITE,
		FILE_SHARE_READ | FILE_SHARE_WRITE,
		&security_attributes,
		CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL,
		NULL);
	if (log_handle == INVALID_HANDLE_VALUE) {
		return 0;
	}

	strcpy_s(mutable_command, sizeof(mutable_command), command);

	startup_info.cb = sizeof(startup_info);
	startup_info.dwFlags = STARTF_USESTDHANDLES;
	startup_info.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
	startup_info.hStdOutput = log_handle;
	startup_info.hStdError = log_handle;

	if (CreateProcessA(NULL, mutable_command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup_info, &process_info) == 0) {
		CloseHandle(log_handle);
		return 0;
	}

	CloseHandle(log_handle);
	WaitForSingleObject(process_info.hProcess, INFINITE);
	if (GetExitCodeProcess(process_info.hProcess, &process_exit_code) == 0) {
		CloseHandle(process_info.hProcess);
		CloseHandle(process_info.hThread);
		return 0;
	}

	CloseHandle(process_info.hProcess);
	CloseHandle(process_info.hThread);

	if (exit_code != NULL) {
		*exit_code = process_exit_code;
	}
	return 1;
}

static int run_process_and_capture_streams(
	const char* command,
	const char* stdout_path,
	const char* stderr_path,
	DWORD* exit_code) {
	SECURITY_ATTRIBUTES security_attributes = { 0 };
	STARTUPINFOA startup_info = { 0 };
	PROCESS_INFORMATION process_info = { 0 };
	HANDLE stdout_handle = INVALID_HANDLE_VALUE;
	HANDLE stderr_handle = INVALID_HANDLE_VALUE;
	char mutable_command[4096] = { 0 };
	DWORD process_exit_code = 0;

	if (command == NULL || stdout_path == NULL || stderr_path == NULL) {
		return 0;
	}

	security_attributes.nLength = sizeof(security_attributes);
	security_attributes.bInheritHandle = TRUE;

	stdout_handle = CreateFileA(
		stdout_path,
		GENERIC_WRITE,
		FILE_SHARE_READ | FILE_SHARE_WRITE,
		&security_attributes,
		CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL,
		NULL);
	if (stdout_handle == INVALID_HANDLE_VALUE) {
		return 0;
	}

	stderr_handle = CreateFileA(
		stderr_path,
		GENERIC_WRITE,
		FILE_SHARE_READ | FILE_SHARE_WRITE,
		&security_attributes,
		CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL,
		NULL);
	if (stderr_handle == INVALID_HANDLE_VALUE) {
		CloseHandle(stdout_handle);
		return 0;
	}

	strcpy_s(mutable_command, sizeof(mutable_command), command);

	startup_info.cb = sizeof(startup_info);
	startup_info.dwFlags = STARTF_USESTDHANDLES;
	startup_info.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
	startup_info.hStdOutput = stdout_handle;
	startup_info.hStdError = stderr_handle;

	if (CreateProcessA(NULL, mutable_command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup_info, &process_info) == 0) {
		CloseHandle(stdout_handle);
		CloseHandle(stderr_handle);
		return 0;
	}

	CloseHandle(stdout_handle);
	CloseHandle(stderr_handle);
	WaitForSingleObject(process_info.hProcess, INFINITE);
	if (GetExitCodeProcess(process_info.hProcess, &process_exit_code) == 0) {
		CloseHandle(process_info.hProcess);
		CloseHandle(process_info.hThread);
		return 0;
	}

	CloseHandle(process_info.hProcess);
	CloseHandle(process_info.hThread);

	if (exit_code != NULL) {
		*exit_code = process_exit_code;
	}
	return 1;
}

static int capture_il_method_text(const char* emitted_path, const char* function_name, char* out_text, size_t out_text_size) {
	FILE* fp = NULL;
	char line[512];
	int in_method = 0;

	if (emitted_path == NULL || function_name == NULL || out_text == NULL || out_text_size == 0) {
		return 0;
	}

	out_text[0] = '\0';
	if (fopen_s(&fp, emitted_path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	while (fgets(line, sizeof(line), fp) != NULL) {
		if (in_method == 0) {
			const char* match = NULL;

			if (strstr(line, ".method") == NULL || strstr(line, "(") == NULL) {
				continue;
			}

			match = strstr(line, function_name);
			while (match != NULL) {
				char previous = match == line ? '\0' : match[-1];
				const char* after = match + strlen(function_name);
				if ((isalnum((unsigned char)previous) == 0 && previous != '_')) {
					while (*after != '\0' && isspace((unsigned char)*after)) {
						after++;
					}
					if (*after == '(') {
						in_method = 1;
						break;
					}
				}
				match = strstr(match + 1, function_name);
			}

			if (in_method == 0) {
				continue;
			}
		}

		if (strlen(out_text) + strlen(line) + 1 < out_text_size) {
			strcat_s(out_text, out_text_size, line);
		}

		if (strstr(line, "} // end of method ") != NULL) {
			const char* match = strstr(line, function_name);
			while (match != NULL) {
				char previous = match == line ? '\0' : match[-1];
				const char* after = match + strlen(function_name);
				if ((isalnum((unsigned char)previous) == 0 && previous != '_')) {
					while (*after != '\0' && isspace((unsigned char)*after)) {
						after++;
					}
					if (*after == '\0') {
						fclose(fp);
						return 1;
					}
				}
				match = strstr(match + 1, function_name);
			}
		}
	}

	fclose(fp);
	return in_method;
}

static int capture_il_type_text(const char* emitted_path, const char* type_name, char* out_text, size_t out_text_size) {
	FILE* fp = NULL;
	char line[512];
	int in_type = 0;

	if (emitted_path == NULL || type_name == NULL || out_text == NULL || out_text_size == 0) {
		return 0;
	}

	out_text[0] = '\0';
	if (fopen_s(&fp, emitted_path, "rb") != 0 || fp == NULL) {
		return 0;
	}

	while (fgets(line, sizeof(line), fp) != NULL) {
		if (in_type == 0) {
			if (strstr(line, ".class") == NULL) {
				continue;
			}

			if (signature_contains_identifier(line, type_name, 0) == 0) {
				continue;
			}

			in_type = 1;
		}

		if (strlen(out_text) + strlen(line) + 1 < out_text_size) {
			strcat_s(out_text, out_text_size, line);
		}

		if (strstr(line, "} // end of class ") != NULL &&
			signature_contains_identifier(line, type_name, 0) == 1) {
			fclose(fp);
			return 1;
		}
	}

	fclose(fp);
	return in_type;
}

static int verify_emit_il_method_text(
	const char* emitted_path,
	const char* function_name,
	emit_il_pattern_expectation* expectation) {
	char method_text[8192] = { 0 };
	const char* cursor = NULL;
	int has_fallback = 0;

	if (function_name == NULL || function_name[0] == '\0' || expectation == NULL) {
		return 1;
	}

	if (capture_il_method_text(emitted_path, function_name, method_text, sizeof(method_text)) != 1) {
		printf("  [emit-il] failed to find emitted IL for function %s\n", function_name);
		return 0;
	}

	has_fallback = strstr(method_text, "unsupported IL fallback:") != NULL ||
		strstr(method_text, "unsupported IL fallback for ") != NULL;
	if (has_fallback && expectation->expect_fallback == 0) {
		printf("  [emit-il] unexpected IL fallback for function %s\n", function_name);
		return 0;
	}
	if (expectation->expect_fallback != 0 && has_fallback == 0) {
		printf("  [emit-il] expected IL fallback for function %s but real IL was emitted\n", function_name);
		return 0;
	}

	cursor = method_text;
	for (int i = 0; i < expectation->pattern_count; i++) {
		cursor = strstr(cursor, expectation->patterns[i]);
		if (cursor == NULL) {
			printf("  [emit-il] failed to find expected IL pattern for %s: %s\n", function_name, expectation->patterns[i]);
			return 0;
		}
		cursor += strlen(expectation->patterns[i]);
	}

	return 1;
}

static int verify_emit_il_type_text(
	const char* emitted_path,
	const char* type_name,
	emit_il_pattern_expectation* expectation) {
	char type_text[8192] = { 0 };
	const char* cursor = NULL;
	int has_unsupported = 0;

	if (type_name == NULL || type_name[0] == '\0' || expectation == NULL) {
		return 1;
	}

	if (capture_il_type_text(emitted_path, type_name, type_text, sizeof(type_text)) != 1) {
		printf("  [emit-il] failed to find emitted IL for type %s\n", type_name);
		return 0;
	}

	has_unsupported = strstr(type_text, "not supported") != NULL ||
		strstr(type_text, "unsupported") != NULL;
	if (has_unsupported && expectation->expect_fallback == 0) {
		printf("  [emit-il] unexpected unsupported type emission for %s\n", type_name);
		return 0;
	}
	if (expectation->expect_fallback != 0 && has_unsupported == 0) {
		printf("  [emit-il] expected unsupported type marker for %s but none was emitted\n", type_name);
		return 0;
	}

	cursor = type_text;
	for (int i = 0; i < expectation->pattern_count; i++) {
		cursor = strstr(cursor, expectation->patterns[i]);
		if (cursor == NULL) {
			printf("  [emit-il] failed to find expected IL type pattern for %s: %s\n", type_name, expectation->patterns[i]);
			return 0;
		}
		cursor += strlen(expectation->patterns[i]);
	}

	return 1;
}

static int read_whole_text_file(const char* path, char** out_text) {
	FILE* fp = NULL;
	long length = 0;
	size_t read_count = 0;
	char* text = NULL;

	if (path == NULL || out_text == NULL) {
		return 0;
	}
	*out_text = NULL;

	if (fopen_s(&fp, path, "rb") != 0 || fp == NULL) {
		return 0;
	}
	if (fseek(fp, 0, SEEK_END) != 0) {
		fclose(fp);
		return 0;
	}
	length = ftell(fp);
	if (length < 0) {
		fclose(fp);
		return 0;
	}
	if (fseek(fp, 0, SEEK_SET) != 0) {
		fclose(fp);
		return 0;
	}

	text = (char*)malloc((size_t)length + 1);
	if (text == NULL) {
		fclose(fp);
		return 0;
	}
	read_count = fread(text, 1, (size_t)length, fp);
	fclose(fp);
	if (read_count != (size_t)length) {
		free(text);
		return 0;
	}

	text[(size_t)length] = '\0';
	*out_text = text;
	return 1;
}

static int verify_runtime_text_output(
	const char* label,
	const char* path,
	const char* expected_text) {
	char* actual_text = NULL;
	int matches = 0;

	if (label == NULL || path == NULL || expected_text == NULL) {
		return 0;
	}

	if (read_whole_text_file(path, &actual_text) != 1) {
		printf("  [run] failed to read %s output\n", label);
		return 0;
	}

	matches = strcmp(actual_text, expected_text) == 0;
	if (matches == 0) {
		printf("  [run] %s mismatch\n", label);
		printf("    expected: \"%s\"\n", expected_text);
		printf("    actual:   \"%s\"\n", actual_text);
	}

	free(actual_text);
	return matches;
}

static int verify_emit_il_file(
	const char* path,
	semanticizer_context* context,
	emit_il_validation_mode* modes,
	emit_il_pattern_expectation* expectations,
	int function_count,
	emit_il_pattern_expectation* type_expectations,
	int type_count,
	const emit_il_runtime_expectation* runtime_expectation) {
	semanticizer_context filtered_context;
	list* filtered_functions = NULL;
	char emitted_path[MAX_PATH_LENGTH] = { 0 };
	char assembly_path[MAX_PATH_LENGTH] = { 0 };
	char emit_log_path[MAX_PATH_LENGTH] = { 0 };
	char ilasm_log_path[MAX_PATH_LENGTH] = { 0 };
	char peverify_log_path[MAX_PATH_LENGTH] = { 0 };
	char run_stdout_path[MAX_PATH_LENGTH] = { 0 };
	char run_stderr_path[MAX_PATH_LENGTH] = { 0 };
	char ilasm_path[MAX_PATH_LENGTH] = { 0 };
	char peverify_path[MAX_PATH_LENGTH] = { 0 };
	char pal_path[MAX_PATH_LENGTH] = { 0 };
	int emit_as_exe = 0;
	char display_path[MAX_PATH_LENGTH] = { 0 };
	char log_display_path[MAX_PATH_LENGTH] = { 0 };
	char command[4096] = { 0 };
	FILE* fp = NULL;
	FILE* log_fp = NULL;
	char log_line[512];
	int ret = 0;
	int validated_count = 0;
	int validated_type_count = 0;
	int saved_stderr = -1;
	int has_runtime_expectation = emit_il_runtime_expectation_has_any(runtime_expectation);
	DWORD process_exit_code = 0;

	if (path == NULL || context == NULL || modes == NULL || expectations == NULL || function_count < 0) {
		return 0;
	}

	filtered_functions = list_create(context->all_functions->length + 1);
	if (filtered_functions == NULL) {
		return 0;
	}

	for (int i = 0; i < context->all_functions->length; i++) {
		function_def* function = (function_def*)list_get(context->all_functions, i);
		if (function == NULL) {
			continue;
		}

		if (function->kind == function_kind_pointer ||
			(i < function_count && modes[i] == emit_il_validation_mode_validate)) {
			if (list_add(filtered_functions, function) != 0) {
				goto cleanup;
			}
			if (i < function_count && modes[i] == emit_il_validation_mode_validate) {
				validated_count++;
			}
		}
	}

	filtered_context = *context;
	filtered_context.all_functions = filtered_functions;

	if (find_ilasm_path(ilasm_path, sizeof(ilasm_path)) != 1) {
		printf("failed to locate ilasm.exe for IL validation\n");
		goto cleanup;
	}
	if (resolve_pal_path(path, pal_path, sizeof(pal_path)) != 1) {
		printf("failed to locate src\\PALIL\\il_pal.il for IL validation\n");
		goto cleanup;
	}

	if (create_test_output_path(path, "il", "emitted.il", emitted_path, sizeof(emitted_path)) != 1 ||
		create_test_output_path(path, "il", "emit.log", emit_log_path, sizeof(emit_log_path)) != 1 ||
		create_test_output_path(path, "il", "assembly.dll", assembly_path, sizeof(assembly_path)) != 1 ||
		create_test_output_path(path, "il", "ilasm.log", ilasm_log_path, sizeof(ilasm_log_path)) != 1 ||
		create_test_output_path(path, "il", "peverify.log", peverify_log_path, sizeof(peverify_log_path)) != 1 ||
		create_test_output_path(path, "il", "run.stdout", run_stdout_path, sizeof(run_stdout_path)) != 1 ||
		create_test_output_path(path, "il", "run.stderr", run_stderr_path, sizeof(run_stderr_path)) != 1) {
		printf("  [emit-il] failed to prepare the output paths\n");
		goto cleanup;
	}

	if (fopen_s(&fp, emitted_path, "wb") != 0 || fp == NULL) {
		printf("  [emit-il] failed to open the IL output file\n");
		goto cleanup;
	}
	if (redirect_stderr_to_path(emit_log_path, &saved_stderr) != 1) {
		printf("  [emit-il] failed to redirect diagnostics\n");
		goto cleanup;
	}
	emit_source_il_set_pal_path(pal_path);
	if (emit_source_il_to_file(&filtered_context, fp) != 1) {
		restore_stderr(saved_stderr);
		saved_stderr = -1;
		printf("  [emit-il] failed to emit IL for validation: %s\n", path);
		goto cleanup;
	}
	restore_stderr(saved_stderr);
	saved_stderr = -1;
	fclose(fp);
	fp = NULL;
	format_display_path(emitted_path, display_path, sizeof(display_path));
	printf("  [emit-il] %s", display_path);
	if (validated_count > 0) {
		printf(" (%d validated functions)", validated_count);
	}
	if (type_expectations != NULL) {
		for (int i = 0; i < type_count; i++) {
			if (type_expectations[i].pattern_count > 0 || type_expectations[i].expect_fallback != 0) {
				validated_type_count++;
			}
		}
	}
	if (validated_type_count > 0) {
		printf(validated_count > 0 ? ", %d validated types" : " (%d validated types)", validated_type_count);
	}
	printf("\n");

	emit_as_exe = text_file_contains(emitted_path, ".entrypoint");
	if (has_runtime_expectation != 0 && emit_as_exe != 1) {
		printf("  [run] runtime expectations require an emitted executable with .entrypoint\n");
		goto cleanup;
	}
	if (emit_as_exe == 1) {
		change_temp_file_extension(assembly_path, sizeof(assembly_path), "exe");
	}

	sprintf_s(command, sizeof(command),
		"\"%s\" /nologo %s /output=\"%s\" \"%s\" \"%s\"",
		ilasm_path,
		emit_as_exe == 1 ? "/exe" : "/dll",
		assembly_path,
		emitted_path,
		pal_path);
	if (run_process_and_capture_output(command, ilasm_log_path, &process_exit_code) != 1) {
		printf("    [ilasm] failed to launch\n");
		goto cleanup;
	}
	print_tool_run_result("ilasm", command, process_exit_code);
	if (process_exit_code != 0) {
		format_display_path(ilasm_log_path, log_display_path, sizeof(log_display_path));
		printf("  [emit-il] failed to assemble emitted IL for %s\n", path);
		printf("    [ilasm] log: %s\n", log_display_path);
		if (fopen_s(&log_fp, ilasm_log_path, "rb") == 0 && log_fp != NULL) {
			while (fgets(log_line, sizeof(log_line), log_fp) != NULL) {
				printf("%s", log_line);
			}
			fclose(log_fp);
			log_fp = NULL;
		}
		goto cleanup;
	}

	for (int i = 0; i < function_count; i++) {
		function_def* function = (function_def*)list_get(context->all_functions, i);
		if (function == NULL || (function->kind & function_kind_with_body) == 0) {
			continue;
		}
		if (modes[i] != emit_il_validation_mode_validate) {
			continue;
		}

		if (verify_emit_il_method_text(emitted_path, function->name, &expectations[i]) != 1) {
			goto cleanup;
		}
	}

	if (type_expectations != NULL && context->all_types != NULL) {
		for (int i = 0; i < type_count; i++) {
			type_def* type = (type_def*)list_get(context->all_types, i);
			char type_name[128] = { 0 };

			if (type == NULL ||
				(type_expectations[i].pattern_count == 0 && type_expectations[i].expect_fallback == 0)) {
				continue;
			}

			if (get_type_primary_name(type, type_name, sizeof(type_name)) != 1) {
				printf("  [emit-il] failed to resolve a type name for validation target %d\n", i);
				goto cleanup;
			}

			if (verify_emit_il_type_text(emitted_path, type_name, &type_expectations[i]) != 1) {
				goto cleanup;
			}
		}
	}

	if (find_peverify_path(peverify_path, sizeof(peverify_path)) == 1) {
		sprintf_s(command, sizeof(command),
			"\"%s\" /nologo \"%s\"",
			peverify_path, assembly_path);
		if (run_process_and_capture_output(command, peverify_log_path, &process_exit_code) != 1) {
			printf("    [peverify] failed to launch\n");
			goto cleanup;
		}
		print_tool_run_result("peverify", command, process_exit_code);
		if (process_exit_code != 0) {
			format_display_path(peverify_log_path, log_display_path, sizeof(log_display_path));
			printf("  [emit-il] failed PE verification for %s\n", path);
			printf("    [peverify] log: %s\n", log_display_path);
			if (fopen_s(&log_fp, peverify_log_path, "rb") == 0 && log_fp != NULL) {
				while (fgets(log_line, sizeof(log_line), log_fp) != NULL) {
					printf("%s", log_line);
				}
				fclose(log_fp);
				log_fp = NULL;
			}
			goto cleanup;
		}
	}

	if (has_runtime_expectation != 0) {
		sprintf_s(command, sizeof(command), "\"%s\"", assembly_path);
		if (run_process_and_capture_streams(command, run_stdout_path, run_stderr_path, &process_exit_code) != 1) {
			printf("    [run] failed to launch\n");
			goto cleanup;
		}
		print_tool_run_result("run", command, process_exit_code);
		if (runtime_expectation->has_exit_code != 0 &&
			(int)process_exit_code != runtime_expectation->exit_code) {
			printf("  [run] exit code mismatch for %s: expected %d, actual %lu\n",
				path,
				runtime_expectation->exit_code,
				(unsigned long)process_exit_code);
			goto cleanup;
		}
		if (runtime_expectation->has_stdout != 0 &&
			verify_runtime_text_output("stdout", run_stdout_path, runtime_expectation->stdout_text) != 1) {
			goto cleanup;
		}
		if (runtime_expectation->has_stderr != 0 &&
			verify_runtime_text_output("stderr", run_stderr_path, runtime_expectation->stderr_text) != 1) {
			goto cleanup;
		}
	}

	ret = 1;

cleanup:
	if (saved_stderr >= 0) {
		restore_stderr(saved_stderr);
	}
	if (fp != NULL) fclose(fp);
	if (log_fp != NULL) fclose(log_fp);
	if (filtered_functions != NULL) {
		list_destroy(filtered_functions);
	}
	if (ret == 1) {
		if (emit_log_path[0] != '\0') DeleteFileA(emit_log_path);
		if (assembly_path[0] != '\0') DeleteFileA(assembly_path);
		if (ilasm_log_path[0] != '\0') DeleteFileA(ilasm_log_path);
		if (peverify_log_path[0] != '\0') DeleteFileA(peverify_log_path);
		if (run_stdout_path[0] != '\0') DeleteFileA(run_stdout_path);
		if (run_stderr_path[0] != '\0') DeleteFileA(run_stderr_path);
	}
	else if (emitted_path[0] != '\0') {
		format_display_path(emitted_path, display_path, sizeof(display_path));
		printf("  [emit-il] kept emitted IL for inspection: %s\n", display_path);
		if (emit_log_path[0] != '\0') {
			format_display_path(emit_log_path, log_display_path, sizeof(log_display_path));
			printf("    [emit-il] diagnostics: %s\n", log_display_path);
		}
		if (has_runtime_expectation != 0 && run_stdout_path[0] != '\0') {
			format_display_path(run_stdout_path, log_display_path, sizeof(log_display_path));
			printf("    [run] stdout: %s\n", log_display_path);
		}
		if (has_runtime_expectation != 0 && run_stderr_path[0] != '\0') {
			format_display_path(run_stderr_path, log_display_path, sizeof(log_display_path));
			printf("    [run] stderr: %s\n", log_display_path);
		}
	}
	return ret;
}

int verify_il_output(const char* path, semanticizer_context* context) {
	emit_il_validation_mode* modes = NULL;
	emit_il_pattern_expectation* expectations = NULL;
	emit_il_pattern_expectation* type_expectations = NULL;
	emit_il_runtime_expectation runtime_expectation;
	int function_count = 0;
	int type_count = 0;
	int has_validation_targets = 0;
	int ret = 1;

	if (path == NULL || context == NULL || context->all_functions == NULL) {
		return 0;
	}

	function_count = context->all_functions->length;
	type_count = context->all_types != NULL ? context->all_types->length : 0;
	if (function_count == 0) {
		if (type_count == 0) {
			return 1;
		}
	}

	modes = (emit_il_validation_mode*)malloc(sizeof(emit_il_validation_mode) * (function_count > 0 ? function_count : 1));
	expectations = (emit_il_pattern_expectation*)malloc(sizeof(emit_il_pattern_expectation) * (function_count > 0 ? function_count : 1));
	if (type_count > 0) {
		type_expectations = (emit_il_pattern_expectation*)malloc(sizeof(emit_il_pattern_expectation) * type_count);
	}
	if (modes == NULL || expectations == NULL || (type_count > 0 && type_expectations == NULL)) {
		if (modes != NULL) free(modes);
		if (expectations != NULL) free(expectations);
		if (type_expectations != NULL) free(type_expectations);
		return 0;
	}

	if (collect_emit_il_function_modes(path, context, modes, function_count) != 1) {
		free(modes);
		free(expectations);
		return 0;
	}
	if (collect_emit_il_pattern_expectations(path, context, expectations, function_count) != 1) {
		free(modes);
		free(expectations);
		if (type_expectations != NULL) free(type_expectations);
		return 0;
	}
	if (collect_emit_il_runtime_expectation(path, &runtime_expectation) != 1) {
		free(modes);
		free(expectations);
		if (type_expectations != NULL) free(type_expectations);
		return 0;
	}
	if (type_count > 0 &&
		collect_emit_il_type_expectations(path, context, type_expectations, type_count) != 1) {
		free(modes);
		free(expectations);
		free(type_expectations);
		return 0;
	}

	for (int i = 0; i < function_count; i++) {
		function_def* function = (function_def*)list_get(context->all_functions, i);
		if (function == NULL || (function->kind & function_kind_with_body) == 0) {
			continue;
		}
		if (modes[i] == emit_il_validation_mode_validate) {
			has_validation_targets = 1;
			break;
		}
	}

	if (has_validation_targets == 0 && type_expectations != NULL) {
		for (int i = 0; i < type_count; i++) {
			if (type_expectations[i].pattern_count > 0 || type_expectations[i].expect_fallback != 0) {
				has_validation_targets = 1;
				break;
			}
		}
	}

	if (emit_il_runtime_expectation_has_any(&runtime_expectation) != 0) {
		has_validation_targets = 1;
	}

	if (has_validation_targets != 0) {
		ret = verify_emit_il_file(path, context, modes, expectations, function_count, type_expectations, type_count, &runtime_expectation);
	}

	free(modes);
	free(expectations);
	if (type_expectations != NULL) free(type_expectations);
	return has_validation_targets == 0 ? 1 : ret;
}
