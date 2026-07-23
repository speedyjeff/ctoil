#include "tokenizer.h"
#include "semanticizer.h"
#include "ctio.h"
#include "emit\c\emit_c.h"
#include "emit\il\emit_il.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "malloc_tracked.h"

#define CTOIL_RESPONSE_LINE_CAPACITY 2048
#define CTOIL_RESPONSE_PATH_CAPACITY 2048

// Command-line front end: parse args, configure the IL emitter, and hand off to
// semanticizer/emit or CTIO link mode.

// todo
//  macro expansion
//  unsuported.cs (test)
//  define that is set to 0.  should this statisfy #ifdef?

/*
* This is a simple test program to test the tokenizer.
* It will open a file and read the tokens.
*/

int parse(tokenizer_token* token, const char* source_path, const char* output_path, int emit_ctio_object, int emit_c);
int dump_all_tokens(tokenizer_token* token);
static void print_usage(const char* exe_name);

typedef enum ctoil_command_kind_enum {
	ctoil_command_none = 0,
	ctoil_command_emit = 1,
	ctoil_command_compile = 2,
	ctoil_command_link = 3
} ctoil_command_kind;

static int path_has_wildcards(const char* path) {
	return path != NULL && (strchr(path, '*') != NULL || strchr(path, '?') != NULL);
}

static int ctoil_is_response_file_arg(const char* path) {
	return path != NULL && path[0] == '@' && path[1] != '\0';
}

static int ctoil_is_response_space(char ch) {
	return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static void free_owned_paths(char* paths[], int count) {
	int i = 0;
	for (; i < count; i++) {
		if (paths[i] != NULL) {
			free(paths[i]);
			paths[i] = NULL;
		}
	}
}

static int add_owned_path(char* paths[], int count, int max_count, const char* path) {
	size_t length = 0;
	char* copy = NULL;

	if (paths == NULL || path == NULL) {
		return -1;
	}
	if (count < 0 || count >= max_count) {
		printf("too many input paths provided\n");
		return -1;
	}

	length = strlen(path);
	copy = (char*)malloc(length + 1);
	if (copy == NULL) {
		printf("err: out of memory while expanding input paths\n");
		return -1;
	}

	strcpy_s(copy, length + 1, path);
	paths[count] = copy;
	return count + 1;
}

static int copy_response_file_path(const char* response_arg, char response_path[], int response_path_length) {
	int src = 1;
	int dest = 0;

	if (response_arg == NULL || response_path == NULL || response_path_length <= 0 ||
		response_arg[0] != '@' || response_arg[1] == '\0') {
		return 0;
	}

	while (response_arg[src] != '\0') {
		if (dest + 1 >= response_path_length) {
			printf("err: response file path is too long: %s\n", response_arg);
			return 0;
		}
		response_path[dest] = response_arg[src];
		dest++;
		src++;
	}
	response_path[dest] = '\0';
	return 1;
}

static int read_response_file_line_path(const char line[], char path[], int path_length) {
	int line_length = 0;
	int start = 0;
	int end = 0;
	int dest = 0;

	if (line == NULL || path == NULL || path_length <= 0) {
		return -1;
	}

	path[0] = '\0';
	line_length = (int)strlen(line);
	// Response files are intentionally one path per line; quoting/globbing stays outside ctoil.
	while (start < line_length && ctoil_is_response_space(line[start]) != 0) {
		start++;
	}
	if (start >= line_length || line[start] == '#') {
		return 0;
	}

	end = line_length;
	while (end > start && ctoil_is_response_space(line[end - 1]) != 0) {
		end--;
	}

	if (end <= start) {
		return 0;
	}
	if (end - start >= path_length) {
		printf("err: response file input path is too long: %s\n", line);
		return -1;
	}

	while (start < end) {
		path[dest] = line[start];
		dest++;
		start++;
	}
	path[dest] = '\0';
	return 1;
}

static int expand_link_response_file(const char* response_arg, char* expanded_paths[], int expanded_count, int max_count) {
	FILE* response_file = NULL;
	char response_path[CTOIL_RESPONSE_PATH_CAPACITY] = { 0 };
	char line[CTOIL_RESPONSE_LINE_CAPACITY] = { 0 };

	if (copy_response_file_path(response_arg, response_path, CTOIL_RESPONSE_PATH_CAPACITY) != 1) {
		return -1;
	}

	response_file = fopen(response_path, "rb");
	if (response_file == NULL) {
		printf("err: failed to open response file %s\n", response_path);
		return -1;
	}

	while (fgets(line, (size_t)CTOIL_RESPONSE_LINE_CAPACITY, response_file) != NULL) {
		char input_path[CTOIL_RESPONSE_PATH_CAPACITY] = { 0 };
		int read_result = read_response_file_line_path(line, input_path, CTOIL_RESPONSE_PATH_CAPACITY);
		if (read_result < 0) {
			fclose(response_file);
			return -1;
		}
		if (read_result == 0) {
			continue;
		}

		if (path_has_wildcards(input_path)) {
			printf("err: wildcard link inputs are not supported; list explicit paths in the response file instead: %s\n", input_path);
			fclose(response_file);
			return -1;
		}

		expanded_count = add_owned_path(expanded_paths, expanded_count, max_count, input_path);
		if (expanded_count < 0) {
			fclose(response_file);
			return -1;
		}
	}

	fclose(response_file);
	return expanded_count;
}

static int expand_link_inputs(char* input_paths[], int input_count, char* expanded_paths[], int max_count) {
	int expanded_count = 0;
	int i = 0;

	for (i = 0; i < input_count; i++) {
		if (ctoil_is_response_file_arg(input_paths[i]) != 0) {
			expanded_count = expand_link_response_file(input_paths[i], expanded_paths, expanded_count, max_count);
			if (expanded_count < 0) {
				return -1;
			}
			continue;
		}

		if (path_has_wildcards(input_paths[i])) {
			printf("err: wildcard link inputs are not supported; use @inputs.rsp instead: %s\n", input_paths[i]);
			return -1;
		}

		expanded_count = add_owned_path(expanded_paths, expanded_count, max_count, input_paths[i]);
		if (expanded_count < 0) {
			return -1;
		}
	}

	return expanded_count;
}

static void print_usage(const char* exe_name) {
	printf("usage:\n");
	printf("  %s emit [--il-pal <path-to-il_pal.il>] [--continue-on-error] [--emit-c] [-o <output.il>] <input.c>\n", exe_name != NULL ? exe_name : "ctoil.exe");
	printf("  %s compile [--il-pal <path-to-il_pal.il>] [--continue-on-error] [-o <output.ctio.il>] <input.c>\n", exe_name != NULL ? exe_name : "ctoil.exe");
	printf("  %s link [--il-pal <path-to-il_pal.il>] [-o <output.il>] <input1.ctio.il|@inputs.rsp> [more.ctio.il...]\n", exe_name != NULL ? exe_name : "ctoil.exe");
	printf("\ncommands:\n");
	printf("  emit     emit IL for a single C translation unit\n");
	printf("  compile  emit a CTIO object for a single C translation unit\n");
	printf("  link     merge one or more CTIO objects into linked IL\n");
}

int main(int argc, char* argv[])
{
#ifdef _DEBUG
	malloc_tracked_reset(0 /* logging */);
#endif

	tokenizer_token* token = NULL;
	char* il_pal_path = NULL;
	char* output_path = NULL;
	char* input_paths[256] = { 0 };
	int input_count = 0;
	int strict_il = 1;
	int emit_ctio_object = 0;
	int emit_c = 0;
	int link_ctio_objects = 0;
	ctoil_command_kind command = ctoil_command_none;

	if (argc <= 1) {
		print_usage(argv[0]);
		return 1;
	}

	if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "help") == 0) {
		print_usage(argv[0]);
		return 0;
	}

	if (strcmp(argv[1], "emit") == 0) {
		command = ctoil_command_emit;
	}
	else if (strcmp(argv[1], "compile") == 0) {
		command = ctoil_command_compile;
	}
	else if (strcmp(argv[1], "link") == 0) {
		command = ctoil_command_link;
	}
	else {
		printf("unknown command: %s\n", argv[1]);
		print_usage(argv[0]);
		return 1;
	}

	emit_ctio_object = command == ctoil_command_compile ? 1 : 0;
	link_ctio_objects = command == ctoil_command_link ? 1 : 0;

	for (int i = 2; i < argc; i++) {
		char* arg = argv[i];
		if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
			print_usage(argv[0]);
			return 0;
		}
		if (strcmp(arg, "--il-pal") == 0) {
			if (i + 1 >= argc) {
				printf("missing path for --il-pal\n");
				print_usage(argv[0]);
				return 1;
			}
			il_pal_path = argv[++i];
			continue;
		}
		if (strncmp(arg, "--il-pal=", 9) == 0) {
			il_pal_path = arg + 9;
			continue;
		}
		if (strcmp(arg, "--il-strict") == 0) {
			strict_il = 1;
			continue;
		}
		if (strcmp(arg, "--continue-on-error") == 0) {
			strict_il = 0;
			continue;
		}
		if (strcmp(arg, "--emit-c") == 0) {
			emit_c = 1;
			continue;
		}
		if (strcmp(arg, "--compile") == 0) {
			printf("use the command verb form instead: %s compile ...\n", argv[0] != NULL ? argv[0] : "ctoil.exe");
			print_usage(argv[0]);
			return 1;
		}
		if (strcmp(arg, "--link") == 0) {
			printf("use the command verb form instead: %s link ...\n", argv[0] != NULL ? argv[0] : "ctoil.exe");
			print_usage(argv[0]);
			return 1;
		}
		if (strcmp(arg, "-o") == 0 || strcmp(arg, "--out") == 0) {
			if (i + 1 >= argc) {
				printf("missing path for %s\n", arg);
				print_usage(argv[0]);
				return 1;
			}
			output_path = argv[++i];
			continue;
		}
		if (strncmp(arg, "--out=", 6) == 0) {
			output_path = arg + 6;
			continue;
		}
		if (arg[0] == '-' && arg[1] != '\0') {
			printf("unknown option: %s\n", arg);
			print_usage(argv[0]);
			return 1;
		}
		if (input_count >= (int)(sizeof(input_paths) / sizeof(input_paths[0]))) {
			printf("too many input paths provided\n");
			return 1;
		}
		input_paths[input_count++] = arg;
	}

	emit_source_il_set_pal_path(il_pal_path);
	emit_source_il_set_strict_unsupported(strict_il);

	if (link_ctio_objects != 0) {
		char* expanded_input_paths[1024] = { 0 };
		int expanded_input_count = 0;
		int link_result = 0;

		if (input_count <= 0) {
			printf("missing ctio input for link\n");
			print_usage(argv[0]);
			return 1;
		}

		// Expand @response files before linking so the linker gets a flat path list.
		expanded_input_count = expand_link_inputs(input_paths, input_count, expanded_input_paths, (int)(sizeof(expanded_input_paths) / sizeof(expanded_input_paths[0])));
		if (expanded_input_count < 0) {
			free_owned_paths(expanded_input_paths, expanded_input_count);
			return 1;
		}

		link_result = ctio_link_files_to_path(expanded_input_paths, expanded_input_count, il_pal_path, output_path);
		free_owned_paths(expanded_input_paths, expanded_input_count);
		return link_result == 1 ? 0 : 1;
	}

	// open a file and read the tokens
	if (input_count > 1) {
		printf("unexpected extra argument: %s\n", input_paths[1]);
		print_usage(argv[0]);
		return 1;
	}
	if (input_count != 1) {
		printf("missing input.c for %s\n", command == ctoil_command_compile ? "compile" : "emit");
		print_usage(argv[0]);
		return 1;
	}
	token = tokenizer_open(input_paths[0]);

	if (token == NULL) {
		printf("failed to open file\n");
		return 1;
	}

	if (parse(token, input_count == 1 ? input_paths[0] : NULL, output_path, emit_ctio_object, emit_c) != 1) {
		tokenizer_close(token);
		return 1;
	}

	tokenizer_close(token);

#ifdef _DEBUG
	// ensure that all memory was freed
	int64_t unfreed_memory = malloc_tracked_get_allocated();
	if (unfreed_memory != 0) {
			printf("unfreed memory: %lld\n", unfreed_memory);
			return 1;
	}
#endif

	return 0;
}

int parse(tokenizer_token* token, const char* source_path, const char* output_path, int emit_ctio_object, int emit_c) {
	semanticizer_context* context = semanticizer_parse(NULL, token);
	FILE* output = stdout;
	char previous_module_name[256] = { 0 };
	const char* existing_module_name = emit_source_il_get_module_name();
	int previous_object_mode = emit_source_il_get_object_mode();

	// check that the tokenizer is done
	if (token->token != END_OF_FILE) {
		tokenizer_error(token, "tokenizer not at end of file, token: %d, text: '%s'", token->token, token->text);
	}

	if (context == NULL || tokenizer_has_reported_error(token)) {
		if (!tokenizer_has_reported_error(token)) {
			tokenizer_error(token, "failed to parse");
		}
		if (context != NULL) {
			semanticizer_destroy(context);
		}
		return 0;
	}

	// emit c (optional)
	if (emit_c) {
		if (emit_source_c(context) != 1) {
			printf("err: failed to emit C\n");
			semanticizer_destroy(context);
			return 0;
		}
		semanticizer_destroy(context);
		return 1;
	}
	// emit il
	if (existing_module_name != NULL) {
		strcpy_s(previous_module_name, sizeof(previous_module_name), existing_module_name);
	}
	// Emitter settings are process-wide, so restore them before returning.
	emit_source_il_set_object_mode(emit_ctio_object);
	emit_source_il_set_module_name(source_path != NULL ? source_path : "module");

	if (output_path != NULL && output_path[0] != '\0') {
		output = fopen(output_path, "wb");
		if (output == NULL) {
			printf("err: failed to open output path %s\n", output_path);
			emit_source_il_set_object_mode(previous_object_mode);
			emit_source_il_set_module_name(previous_module_name[0] != '\0' ? previous_module_name : NULL);
			semanticizer_destroy(context);
			return 0;
		}
	}

	if (emit_source_il_to_file(context, output) != 1) {
		if (output != NULL && output != stdout) {
			fclose(output);
		}
		emit_source_il_set_object_mode(previous_object_mode);
		emit_source_il_set_module_name(previous_module_name[0] != '\0' ? previous_module_name : NULL);
		printf("err: failed to emit IL\n");
		semanticizer_destroy(context);
		return 0;
	}
	if (output != NULL && output != stdout) {
		fclose(output);
	}

	emit_source_il_set_object_mode(previous_object_mode);
	emit_source_il_set_module_name(previous_module_name[0] != '\0' ? previous_module_name : NULL);

	semanticizer_destroy(context);
	return 1;
}

int dump_all_tokens(tokenizer_token* token) {
	if (token == NULL) {
		printf("failed to open file\n");
		return 1;
	}

	while (token->token != INVALID &&
		token->token != END_OF_FILE) {
		printf("[%d] '%s'\n", token->token, token->text);
		if (token->token != START_OF_FILE && strlen(token->text) == 0) {
			printf("bad token: %d\n", token->token);
			break;
		}
		token = tokenizer_next(token);
	}

	if (token->token == INVALID) {
		if (!tokenizer_has_reported_error(token)) {
			tokenizer_error(token, "invalid token '%s'", token->text);
		}
	}

	return 0;
}
