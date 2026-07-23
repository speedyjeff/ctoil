#include "..\ctoil\tokenizer.h"
#include "..\ctoil\semanticizer.h"
#include "..\ctoil\malloc_tracked.h"
#include "test_harness.h"
#include "verify_c.h"
#include "verify_il.h"
#include <ctype.h>
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <windows.h>

static const char* file_name_from_path(const char* path) {
	const char* file_name = NULL;
	const char* alternate = NULL;

	if (path == NULL) {
		return "";
	}

	file_name = strrchr(path, '\\');
	alternate = strrchr(path, '/');
	if (file_name == NULL || (alternate != NULL && alternate > file_name)) {
		file_name = alternate;
	}

	return file_name != NULL ? file_name + 1 : path;
}

static void sanitize_file_stem(const char* source_path, char* out_stem, size_t out_stem_size) {
	const char* file_name = file_name_from_path(source_path);
	size_t length = 0;

	if (out_stem == NULL || out_stem_size == 0) {
		return;
	}

	out_stem[0] = '\0';
	if (file_name == NULL) {
		return;
	}

	while (file_name[length] != '\0' &&
		length + 1 < out_stem_size) {
		unsigned char ch = (unsigned char)file_name[length];
		out_stem[length] = (char)(isalnum(ch) || ch == '_' || ch == '-' || ch == '.' ? ch : '_');
		length++;
	}

	if (length == 0) {
		strcpy_s(out_stem, out_stem_size, "output");
		return;
	}

	out_stem[length] = '\0';
}

static int ensure_directory_tree(const char* path) {
	char partial[MAX_PATH_LENGTH] = { 0 };
	size_t start_index = 0;

	if (path == NULL || path[0] == '\0') {
		return 0;
	}

	strcpy_s(partial, sizeof(partial), path);
	if (partial[1] == ':') {
		start_index = 3;
	}

	for (size_t i = start_index; partial[i] != '\0'; i++) {
		char saved = partial[i];
		if (saved != '\\' && saved != '/') {
			continue;
		}

		partial[i] = '\0';
		if (partial[0] != '\0' && CreateDirectoryA(partial, NULL) == 0) {
			DWORD error = GetLastError();
			if (error != ERROR_ALREADY_EXISTS) {
				return 0;
			}
		}
		partial[i] = saved;
	}

	if (CreateDirectoryA(partial, NULL) == 0) {
		DWORD error = GetLastError();
		if (error != ERROR_ALREADY_EXISTS) {
			return 0;
		}
	}

	return 1;
}

static int resolve_output_root(const char* source_path, char* out_root, size_t out_root_size) {
	char full_path[MAX_PATH_LENGTH] = { 0 };
	char* src_marker = NULL;
	DWORD full_path_length = 0;

	if (out_root == NULL || out_root_size == 0) {
		return 0;
	}

	out_root[0] = '\0';
	if (source_path != NULL && source_path[0] != '\0') {
		full_path_length = GetFullPathNameA(source_path, (DWORD)sizeof(full_path), full_path, NULL);
		if (full_path_length > 0 && full_path_length < sizeof(full_path)) {
			src_marker = strstr(full_path, "\\src\\");
			if (src_marker != NULL) {
				size_t root_length = (size_t)(src_marker - full_path);
				strncpy_s(out_root, out_root_size, full_path, root_length);
				return 1;
			}
		}
	}

	full_path_length = GetCurrentDirectoryA((DWORD)out_root_size, out_root);
	return full_path_length > 0 && full_path_length < out_root_size;
}

int verify_all_tokens(const char* path, int dump_all_tokens) {
	tokenizer_token* token = tokenizer_open(path);

	if (token == NULL) {
		printf("failed to open file\n");
		tokenizer_close(token);
		return 0;
	}

	while (token->token != INVALID &&
		token->token != END_OF_FILE) {
		if (dump_all_tokens != 0) printf("[%d] '%s'\n", token->token, token->text);
		token = tokenizer_next(token);
	}

	if (token->token == INVALID) {
		if (!tokenizer_has_reported_error(token)) {
			tokenizer_error(token, "invalid token '%s'", token->text);
		}
		tokenizer_close(token);
		return 0;
	}

	// cleanup
	tokenizer_close(token);

	return 1;
}

semanticizer_context* verify_parse(const char* path) {
	tokenizer_token* token = tokenizer_open(path);

	if (token == NULL) {
		printf("failed to open file\n");
		tokenizer_close(token);
		return 0;
	}

	semanticizer_context* context = semanticizer_parse(NULL, token);
	if (context == NULL || tokenizer_has_reported_error(token)) {
		if (!tokenizer_has_reported_error(token)) {
			tokenizer_error(token, "failed to parse");
		}
		if (context != NULL) {
			semanticizer_destroy(context);
			context = NULL;
		}
	}

	// cleanup
	tokenizer_close(token);

	return context;
}

int create_temp_path(char* out_path, size_t out_path_size) {
	if (out_path == NULL || out_path_size < MAX_PATH_LENGTH) {
		return 0;
	}

	char temp_path[MAX_PATH_LENGTH];
	if (GetTempPathA(MAX_PATH_LENGTH, temp_path) == 0) {
		return 0;
	}

	if (GetTempFileNameA(temp_path, "cto", 0, out_path) == 0) {
		return 0;
	}

	return 1;
}

int create_test_output_path(const char* source_path, const char* category, const char* suffix, char* out_path, size_t out_path_size) {
	char output_root[MAX_PATH_LENGTH] = { 0 };
	char artifact_dir[MAX_PATH_LENGTH] = { 0 };
	char file_stem[128] = { 0 };

	if (source_path == NULL || category == NULL || suffix == NULL || out_path == NULL || out_path_size == 0) {
		return 0;
	}

	if (resolve_output_root(source_path, output_root, sizeof(output_root)) != 1) {
		return 0;
	}

	sprintf_s(artifact_dir, sizeof(artifact_dir), "%s\\build\\test-output\\%s", output_root, category);
	if (ensure_directory_tree(artifact_dir) != 1) {
		return 0;
	}

	sanitize_file_stem(source_path, file_stem, sizeof(file_stem));
	return sprintf_s(out_path, out_path_size, "%s\\%s.%s", artifact_dir, file_stem, suffix) > 0;
}

void format_display_path(const char* path, char* display_path, size_t display_path_size) {
	char current_directory[MAX_PATH_LENGTH] = { 0 };
	size_t current_directory_length = 0;

	if (display_path == NULL || display_path_size == 0) {
		return;
	}

	display_path[0] = '\0';
	if (path == NULL) {
		return;
	}

	if (GetCurrentDirectoryA((DWORD)sizeof(current_directory), current_directory) > 0) {
		current_directory_length = strlen(current_directory);
		if (_strnicmp(path, current_directory, current_directory_length) == 0 &&
			(path[current_directory_length] == '\\' || path[current_directory_length] == '/')) {
			strcpy_s(display_path, display_path_size, path + current_directory_length + 1);
			return;
		}
	}

	strcpy_s(display_path, display_path_size, path);
}

int redirect_stderr_to_path(const char* log_path, int* saved_fd) {
	int log_fd = -1;

	if (log_path == NULL || saved_fd == NULL) {
		return 0;
	}

	fflush(stderr);
	*saved_fd = _dup(_fileno(stderr));
	if (*saved_fd < 0) {
		return 0;
	}

	if (_sopen_s(&log_fd, log_path, _O_CREAT | _O_TRUNC | _O_WRONLY, _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0) {
		_close(*saved_fd);
		*saved_fd = -1;
		return 0;
	}

	if (_dup2(log_fd, _fileno(stderr)) != 0) {
		_close(log_fd);
		_close(*saved_fd);
		*saved_fd = -1;
		return 0;
	}

	_close(log_fd);
	return 1;
}

void restore_stderr(int saved_fd) {
	if (saved_fd < 0) {
		return;
	}

	fflush(stderr);
	_dup2(saved_fd, _fileno(stderr));
	_close(saved_fd);
}

int verify_c_phase(const char* path, semanticizer_context* context) {
	return verify_c_output(path, context);
}

int verify_il_phase(const char* path, semanticizer_context* context) {
	return verify_il_output(path, context);
}

int read_all_files(const char* basePath, const char* filter) {
	if (basePath == NULL || filter == NULL) {
		return 0;
	}

	char directoryPath[MAX_PATH_LENGTH];
	char path[MAX_PATH_LENGTH];
	WIN32_FIND_DATAA findFileData;
	HANDLE hFind = NULL;

	// concat the path and filter
	sprintf_s(directoryPath, MAX_PATH_LENGTH, "%s%s", basePath, filter);

	// open up all the source files and read the tokens
	hFind = FindFirstFileA(directoryPath, &findFileData);
	if (hFind == INVALID_HANDLE_VALUE) {
		if (GetLastError() == ERROR_FILE_NOT_FOUND) {
			return 1;
		}
		printf("Error opening directory\n");
		return 0;
	}

	// process each file
	do {
		printf("[test] %s\n", findFileData.cFileName);
		// verify the tokens
		sprintf_s(path, MAX_PATH_LENGTH, "%s%s", basePath, findFileData.cFileName);

#ifdef _DEBUG
		malloc_tracked_reset(0 /* enable logging */);
#endif
		int ret = verify_all_tokens(path, 0 /*dump_all_tokens*/);
		if (ret != 1) {
			printf("  [tokenize] failed\n");
			return 0;
		}
#ifdef _DEBUG
		// ensure that all memory was freed
		int64_t unfreed_memory = malloc_tracked_get_allocated();
		if (unfreed_memory != 0) {
			printf("  [memory] unfreed bytes: %lld\n", unfreed_memory);
			return 0;
		}
#endif

		// ensure that the files parse
#ifdef _DEBUG
		malloc_tracked_reset(0 /* enable logging */);
#endif
		semanticizer_context* context = verify_parse(path);
		if (context == NULL) {
			printf("  [parse] failed\n");
			return 0;
		}

		if (verify_c_phase(path, context) != 1) {
			semanticizer_destroy(context);
			return 0;
		}
		if (verify_il_phase(path, context) != 1) {
			semanticizer_destroy(context);
			return 0;
		}
		semanticizer_destroy(context);
#ifdef _DEBUG
		// ensure that all memory was freed
		unfreed_memory = malloc_tracked_get_allocated();
		if (unfreed_memory != 0) {
			printf("  [memory] unfreed bytes: %lld\n", unfreed_memory);
			return 0;
		}
#endif

	} while (FindNextFileA(hFind, &findFileData) != 0);

	// cleanup
	FindClose(hFind);

	return 1;
}


int main(int argc, char* argv[]) {
	// run all source files through the tokenizer and parser
	const char* basePath_parser = "src\\ctoil\\";
	const char* basePath_tests = "src\\ctoil.tests\\";
	const char* basePath_runtime = "src\\ctoil.tests\\runtime\\";
	const char* filter_c = "*.c";
	const char* filter_h = "*.h";
	int ret = 0;

	if (argc > 1) {
		// use the first argument as the base path
		printf("[scan] %s%s\n", argv[1], filter_c);
		ret = read_all_files(argv[1], filter_c);
		if (ret != 1) {
			printf("failed to parse source\n");
			return 1;
		}
		printf("[scan] %s%s\n", argv[1], filter_h);
		ret = read_all_files(argv[1], filter_h);
		if (ret != 1) {
			printf("failed to parse source\n");
			return 1;
		}
		return 0;
	}

	// parse the source
	printf("[scan] %s%s\n", basePath_tests, filter_c);
	ret = read_all_files(basePath_tests, filter_c);
	if (ret != 1) {
		printf("failed to parse source\n");
		return 1;
	}
	printf("[scan] %s%s\n", basePath_runtime, filter_c);
	ret = read_all_files(basePath_runtime, filter_c);
	if (ret != 1) {
		printf("failed to parse source\n");
		return 1;
	}
	printf("[scan] %s%s\n", basePath_parser, filter_c);
	ret = read_all_files(basePath_parser, filter_c);
	if (ret != 1) {
		printf("failed to parse source\n");
		return 1;
	}
	printf("[scan] %s%s\n", basePath_parser, filter_h);
	ret = read_all_files(basePath_parser, filter_h);
	if (ret != 1) {
		printf("failed to parse source\n");
		return 1;
	}

	return 0;
}

