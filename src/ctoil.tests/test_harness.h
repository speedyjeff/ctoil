#pragma once

#include "..\ctoil\semanticizer.h"
#include <stddef.h>

#define MAX_PATH_LENGTH 1024

int verify_all_tokens(const char* path, int dump_all_tokens);
semanticizer_context* verify_parse(const char* path);
int create_temp_path(char* out_path, size_t out_path_size);
int create_test_output_path(const char* source_path, const char* category, const char* suffix, char* out_path, size_t out_path_size);
void format_display_path(const char* path, char* display_path, size_t display_path_size);
int redirect_stderr_to_path(const char* log_path, int* saved_fd);
void restore_stderr(int saved_fd);
