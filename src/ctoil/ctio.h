#pragma once

#include <stdio.h>

// Link CTIO object sections plus optional PAL IL into one assemblable IL file.
int ctio_link_files_to_file(const char* input_paths[], int input_count, const char* pal_path, FILE* output);
int ctio_link_files_to_path(const char* input_paths[], int input_count, const char* pal_path, const char* output_path);
