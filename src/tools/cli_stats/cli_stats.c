#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

// simple tool to count lines of code (demonstration for emit_il)

typedef struct CliStatsStruct {
	int lines;
	int words;
	int comments;
	int chars;
	int alpha;
	int digits;
	int64_t bytes;
} CliStats;

typedef struct CliScratchStruct {
	char temp_directory[1024];
	char listing_path[1024];
	char command[4096];
	char file_name[1024];
	char path[1024];
	char report_path[1024];
	char summary[512];
} CliScratch;

static int CliHasSupportedExtension(const char* path) {
	int length = 0;

	if (path == NULL) {
		return 0;
	}

	length = (int)strlen(path);
	if (length >= 2 && path[length - 2] == '.' && tolower((unsigned char)path[length - 1]) == 'c') {
		return 1;
	}
	if (length >= 2 && path[length - 2] == '.' && tolower((unsigned char)path[length - 1]) == 'h') {
		return 1;
	}
	if (length >= 4 &&
		path[length - 4] == '.' &&
		tolower((unsigned char)path[length - 3]) == 't' &&
		tolower((unsigned char)path[length - 2]) == 'x' &&
		tolower((unsigned char)path[length - 1]) == 't') {
		return 1;
	}
	if (length >= 3 &&
		path[length - 3] == '.' &&
		tolower((unsigned char)path[length - 2]) == 'm' &&
		tolower((unsigned char)path[length - 1]) == 'd') {
		return 1;
	}

	return 0;
}

static void CliZeroStats(CliStats* stats) {
	if (stats == NULL) {
		return;
	}

	stats->lines = 0;
	stats->words = 0;
	stats->comments = 0;
	stats->chars = 0;
	stats->alpha = 0;
	stats->digits = 0;
	stats->bytes = 0;
}

static void CliZeroScratch(CliScratch* scratch) {
	if (scratch == NULL) {
		return;
	}

	scratch->temp_directory[0] = '\0';
	scratch->listing_path[0] = '\0';
	scratch->command[0] = '\0';
	scratch->file_name[0] = '\0';
	scratch->path[0] = '\0';
	scratch->report_path[0] = '\0';
	scratch->summary[0] = '\0';
}

static void CliAddStats(CliStats* total, const CliStats* delta) {
	if (total == NULL || delta == NULL) {
		return;
	}

	total->lines += delta->lines;
	total->words += delta->words;
	total->comments += delta->comments;
	total->chars += delta->chars;
	total->alpha += delta->alpha;
	total->digits += delta->digits;
	total->bytes += delta->bytes;
}

static void CliFinalizeLineCount(CliStats* stats, int last_character) {
	if (stats == NULL) {
		return;
	}

	if (stats->bytes > 0 && last_character != '\n') {
		stats->lines += 1;
	}
}

static void CliCountText(const char* text, CliStats* stats) {
	int in_word = 0;
	int i = 0;
	int last_character = 0;

	if (text == NULL || stats == NULL) {
		return;
	}

	for (i = 0; text[i] != '\0'; i++) {
		unsigned char current = (unsigned char)text[i];
		unsigned char next = (unsigned char)text[i + 1];

		stats->chars += 1;
		stats->bytes += 1;
		if (isalpha(current)) {
			stats->alpha += 1;
		}
		if (isdigit(current)) {
			stats->digits += 1;
		}
		if (current == '\n') {
			stats->lines += 1;
		}

		if (isalnum(current) || current == '_') {
			if (in_word == 0) {
				stats->words += 1;
				in_word = 1;
			}
		}
		else if (isspace(current) || (isalnum(current) || current == '_') == 0) {
			in_word = 0;
		}

		if ((current == '/' && next == '/') || (current == '/' && next == '*')) {
			stats->comments += 1;
		}
		last_character = current;
	}

	CliFinalizeLineCount(stats, last_character);
}

static void CliPrintUsage(const char* exe_name) {
	printf("usage: %s <file-or-directory> [-l|-w|-c|-m] [--report] [--self-test] [--verbose]\n", exe_name);
	printf("  -l lines   -w words   -c comment markers   -m chars\n");
	printf("  --report writes a temporary summary file\n");
	printf("  --self-test echoes the generated report through cmd.exe\n");
}

static int CliProcessFile(const char* path, CliStats* stats, int verbose) {
	FILE* input = NULL;
	int in_word = 0;
	int previous = 0;
	int next = 0;
	if (path == NULL || stats == NULL) {
		return 0;
	}

	input = fopen(path, "rb");
	if (input == NULL) {
		printf("failed to open file: %s\n", path);
		return 0;
	}

	while ((next = fgetc(input)) != -1) {
		unsigned char current = (unsigned char)next;

		stats->chars += 1;
		stats->bytes += 1;
		if (isalpha(current)) {
			stats->alpha += 1;
		}
		if (isdigit(current)) {
			stats->digits += 1;
		}
		if (current == '\n') {
			stats->lines += 1;
		}

		if (isalnum(current) || current == '_') {
			if (in_word == 0) {
				stats->words += 1;
				in_word = 1;
			}
		}
		else if (isspace(current) || (isalnum(current) || current == '_') == 0) {
			in_word = 0;
		}

		if ((previous == '/' && current == '/') || (previous == '/' && current == '*')) {
			stats->comments += 1;
		}
		previous = current;
	}

	CliFinalizeLineCount(stats, previous);
	fclose(input);
	if (verbose != 0) {
		printf("[file] %s\n", path);
	}
	return 1;
}

static int CliProcessDirectory(const char* directory_path, CliStats* stats, CliScratch* scratch, int verbose) {
	FILE* listing = NULL;
	int next = 0;
	int file_name_length = 0;
	int listed_anything = 0;
	int directory_path_length = 0;

	if (scratch == NULL) {
		return 0;
	}

	scratch->file_name[0] = '\0';

	if (directory_path == NULL || stats == NULL) {
		return 0;
	}

	directory_path_length = (int)strlen(directory_path);

	if (GetTempPathA(1024, scratch->temp_directory) == 0 ||
		GetTempFileNameA(scratch->temp_directory, "cst", 0, scratch->listing_path) == 0) {
		printf("failed to scan directory: %s\n", directory_path);
		return 0;
	}

	sprintf_s(scratch->command, 4096, "cmd /c dir /b /a-d \"%s\" > \"%s\"", directory_path, scratch->listing_path);
	if (system(scratch->command) != 0) {
		DeleteFileA(scratch->listing_path);
		printf("failed to scan directory: %s\n", directory_path);
		return 0;
	}

	listing = fopen(scratch->listing_path, "rb");
	if (listing == NULL) {
		DeleteFileA(scratch->listing_path);
		printf("failed to scan directory: %s\n", directory_path);
		return 0;
	}

	for (;;) {
		next = fgetc(listing);
		if (next == -1) {
			scratch->file_name[file_name_length] = '\0';
			if (file_name_length > 0) {
				CliStats file_stats;
				int name_length = (int)strlen(scratch->file_name);
				if ((name_length >= 2 && scratch->file_name[name_length - 2] == '.' && tolower((unsigned char)scratch->file_name[name_length - 1]) == 'c') ||
					(name_length >= 2 && scratch->file_name[name_length - 2] == '.' && tolower((unsigned char)scratch->file_name[name_length - 1]) == 'h') ||
					(name_length >= 4 &&
						scratch->file_name[name_length - 4] == '.' &&
						tolower((unsigned char)scratch->file_name[name_length - 3]) == 't' &&
						tolower((unsigned char)scratch->file_name[name_length - 2]) == 'x' &&
						tolower((unsigned char)scratch->file_name[name_length - 1]) == 't') ||
					(name_length >= 3 &&
						scratch->file_name[name_length - 3] == '.' &&
						tolower((unsigned char)scratch->file_name[name_length - 2]) == 'm' &&
						tolower((unsigned char)scratch->file_name[name_length - 1]) == 'd')) {
					FILE* input = NULL;
					int in_word = 0;
					int previous = 0;
					int current_value = 0;
					if (directory_path_length > 0 &&
						(directory_path[directory_path_length - 1] == '\\' || directory_path[directory_path_length - 1] == '/')) {
						sprintf_s(scratch->path, 1024, "%s%s", directory_path, scratch->file_name);
					}
					else {
						sprintf_s(scratch->path, 1024, "%s\\%s", directory_path, scratch->file_name);
					}
					CliZeroStats(&file_stats);
					input = fopen(scratch->path, "rb");
					if (input != NULL) {
						while ((current_value = fgetc(input)) != -1) {
							unsigned char current = (unsigned char)current_value;

							file_stats.chars += 1;
							file_stats.bytes += 1;
							if (isalpha(current)) {
								file_stats.alpha += 1;
							}
							if (isdigit(current)) {
								file_stats.digits += 1;
							}
							if (current == '\n') {
								file_stats.lines += 1;
							}

							if (isalnum(current) || current == '_') {
								if (in_word == 0) {
									file_stats.words += 1;
									in_word = 1;
								}
							}
							else if (isspace(current) || (isalnum(current) || current == '_') == 0) {
								in_word = 0;
							}

							if ((previous == '/' && current == '/') || (previous == '/' && current == '*')) {
								file_stats.comments += 1;
							}
							previous = current;
						}

						CliFinalizeLineCount(&file_stats, previous);
						fclose(input);
						if (verbose != 0) {
							printf("[file] %s\n", scratch->path);
						}
						CliAddStats(stats, &file_stats);
						listed_anything = 1;
					}
				}
			}
			break;
		}

		if (next == '\r') {
			continue;
		}

		if (next == '\n') {
			CliStats file_stats;
			int name_length = 0;
			scratch->file_name[file_name_length] = '\0';
			name_length = (int)strlen(scratch->file_name);
			if (scratch->file_name[0] != '\0' &&
				((name_length >= 2 && scratch->file_name[name_length - 2] == '.' && tolower((unsigned char)scratch->file_name[name_length - 1]) == 'c') ||
				 (name_length >= 2 && scratch->file_name[name_length - 2] == '.' && tolower((unsigned char)scratch->file_name[name_length - 1]) == 'h') ||
				 (name_length >= 4 &&
				  scratch->file_name[name_length - 4] == '.' &&
				  tolower((unsigned char)scratch->file_name[name_length - 3]) == 't' &&
				  tolower((unsigned char)scratch->file_name[name_length - 2]) == 'x' &&
				  tolower((unsigned char)scratch->file_name[name_length - 1]) == 't') ||
				 (name_length >= 3 &&
				  scratch->file_name[name_length - 3] == '.' &&
				  tolower((unsigned char)scratch->file_name[name_length - 2]) == 'm' &&
				  tolower((unsigned char)scratch->file_name[name_length - 1]) == 'd'))) {
				FILE* input = NULL;
				int in_word = 0;
				int previous = 0;
				int current_value = 0;
				if (directory_path_length > 0 &&
					(directory_path[directory_path_length - 1] == '\\' || directory_path[directory_path_length - 1] == '/')) {
					sprintf_s(scratch->path, 1024, "%s%s", directory_path, scratch->file_name);
				}
				else {
					sprintf_s(scratch->path, 1024, "%s\\%s", directory_path, scratch->file_name);
				}
				CliZeroStats(&file_stats);
				input = fopen(scratch->path, "rb");
				if (input != NULL) {
					while ((current_value = fgetc(input)) != -1) {
						unsigned char current = (unsigned char)current_value;

						file_stats.chars += 1;
						file_stats.bytes += 1;
						if (isalpha(current)) {
							file_stats.alpha += 1;
						}
						if (isdigit(current)) {
							file_stats.digits += 1;
						}
						if (current == '\n') {
							file_stats.lines += 1;
						}

						if (isalnum(current) || current == '_') {
							if (in_word == 0) {
								file_stats.words += 1;
								in_word = 1;
							}
						}
						else if (isspace(current) || (isalnum(current) || current == '_') == 0) {
							in_word = 0;
						}

						if ((previous == '/' && current == '/') || (previous == '/' && current == '*')) {
							file_stats.comments += 1;
						}
						previous = current;
					}

					CliFinalizeLineCount(&file_stats, previous);
					fclose(input);
					if (verbose != 0) {
						printf("[file] %s\n", scratch->path);
					}
					CliAddStats(stats, &file_stats);
					listed_anything = 1;
				}
			}
			file_name_length = 0;
			scratch->file_name[0] = '\0';
			continue;
		}

		if (file_name_length + 1 < 1024) {
			scratch->file_name[file_name_length++] = (char)next;
		}
	}

	fclose(listing);
	DeleteFileA(scratch->listing_path);
	return listed_anything != 0 || stats != NULL;
}

static int CliWriteReportAndSelfTest(const CliStats* stats, CliScratch* scratch, int write_report, int run_self_test) {
	FILE* report = NULL;

	if (stats == NULL || scratch == NULL) {
		return 0;
	}

	scratch->report_path[0] = '\0';

	if (write_report != 0) {
		if (GetTempPathA(1024, scratch->temp_directory) == 0 ||
			GetTempFileNameA(scratch->temp_directory, "cst", 0, scratch->report_path) == 0) {
			printf("failed to write temp report\n");
			return 0;
		}

		report = fopen(scratch->report_path, "wb");
		if (report == NULL) {
			printf("failed to write temp report\n");
			return 0;
		}

		sprintf_s(
			scratch->summary,
			512,
			"lines=%d words=%d comments=%d chars=%d alpha=%d digits=%d bytes=%lld\n",
			stats->lines,
			stats->words,
			stats->comments,
			stats->chars,
			stats->alpha,
			stats->digits,
			stats->bytes);
		fputs(scratch->summary, report);
		fflush(report);
		fclose(report);
		printf("report=%s\n", scratch->report_path);
	}

	if (run_self_test != 0) {
		if (scratch->report_path[0] != '\0') {
			sprintf_s(scratch->command, 4096, "cmd /c type \"%s\"", scratch->report_path);
		}
		else {
			strcpy_s(scratch->command, 4096, "cmd /c echo cli_stats self-test");
		}

		if (system(scratch->command) == 0) {
			printf("self-test=ok\n");
		}
		else {
			printf("self-test=failed\n");
			return 0;
		}
	}

	return 1;
}

static void CliPrintSelectedOutput(int option_code, const CliStats* stats) {
	if (stats == NULL) {
		return;
	}

	if (option_code == 1) {
		printf("%d\n", stats->lines);
	}
	else if (option_code == 2) {
		printf("%d\n", stats->words);
	}
	else if (option_code == 3) {
		printf("%d\n", stats->comments);
	}
	else if (option_code == 4) {
		printf("%d\n", stats->chars);
	}
	else {
		printf(
			"lines=%d words=%d comments=%d chars=%d alpha=%d digits=%d bytes=%lld\n",
			stats->lines,
			stats->words,
			stats->comments,
			stats->chars,
			stats->alpha,
			stats->digits,
			stats->bytes);
	}
}

int CliStatsMain(int argc, char* argv[]) {
	CliStats stats;
	CliScratch scratch;
	int option_code = 0;
	int write_report = 0;
	int run_self_test = 0;
	int verbose = 0;
	int path_kind = 0;

	CliZeroStats(&stats);
	CliZeroScratch(&scratch);

	if (argc < 2) {
		CliPrintUsage(argv[0]);
		return 1;
	}

	for (int i = 2; i < argc; i++) {
		char* argument = argv[i];
		if (argument == NULL) {
			CliPrintUsage(argv[0]);
			return 1;
		}
		if (strcmp(argument, "-l") == 0) {
			option_code = 1;
		}
		else if (strcmp(argument, "-w") == 0) {
			option_code = 2;
		}
		else if (strcmp(argument, "-c") == 0) {
			option_code = 3;
		}
		else if (strcmp(argument, "-m") == 0) {
			option_code = 4;
		}
		else if (strcmp(argument, "--report") == 0) {
			write_report = 1;
		}
		else if (strcmp(argument, "--self-test") == 0) {
			run_self_test = 1;
		}
		else if (strcmp(argument, "--verbose") == 0) {
			verbose = 1;
		}
		else {
			CliPrintUsage(argv[0]);
			return 1;
		}
	}

	path_kind = (int)GetFileAttributesA(argv[1]);
	if (path_kind == -1) {
		printf("path not found: %s\n", argv[1]);
		return 1;
	}

	if ((path_kind & 16) != 0) {
		if (CliProcessDirectory(argv[1], &stats, &scratch, verbose) != 1) {
			return 1;
		}
	}
	else {
		if (CliProcessFile(argv[1], &stats, verbose) != 1) {
			return 1;
		}
	}

	if (CliWriteReportAndSelfTest(&stats, &scratch, write_report, run_self_test) != 1) {
		return 1;
	}

	CliPrintSelectedOutput(option_code, &stats);
	return 0;
}

int main(int argc, char* argv[]) {
	return CliStatsMain(argc, argv);
}
