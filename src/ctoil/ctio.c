#include "ctio.h"
#include "list.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// CTIO object files split generated IL into sections so multiple translation
// units can be linked deterministically without re-parsing full C sources.

typedef enum ctio_section_enum {
	ctio_section_none = 0,
	ctio_section_types = 1,
	ctio_section_globals = 2,
	ctio_section_init = 3,
	ctio_section_methods = 4
} ctio_section;

typedef struct ctio_text_block_struct {
	char name[128];
	char source_path[512];
	char header_line[512];
	char* text;
} ctio_text_block;

typedef struct ctio_object_sections_struct {
	char module_name[128];
	char* types_text;
	char* globals_text;
	char* init_text;
char* methods_text;
} ctio_object_sections;

#define CTIO_OBJECT_SECTION_BUFFER_CAPACITY 8388608

// Static buffers avoid self-compiled malloc/string-destination edge cases when
// linking large generated IL sections.
static char ctio_types_buf[CTIO_OBJECT_SECTION_BUFFER_CAPACITY];
static char ctio_globals_buf[CTIO_OBJECT_SECTION_BUFFER_CAPACITY];
static char ctio_init_buf[CTIO_OBJECT_SECTION_BUFFER_CAPACITY];
static char ctio_methods_buf[CTIO_OBJECT_SECTION_BUFFER_CAPACITY];
static char ctio_collect_block_buf[CTIO_OBJECT_SECTION_BUFFER_CAPACITY];

static void ctio_free_text(char** text) {
	if (*text != NULL) {
		free(*text);
		*text = NULL;
	}
}

static void ctio_free_sections(ctio_object_sections* sections) {
	if (sections == NULL) {
		return;
	}

	ctio_free_text(&sections->types_text);
	ctio_free_text(&sections->globals_text);
	ctio_free_text(&sections->init_text);
	ctio_free_text(&sections->methods_text);
	sections->module_name[0] = '\0';
}

static void ctio_destroy_block(void* value) {
	ctio_text_block* block = (ctio_text_block*)value;
	if (block == NULL) {
		return;
	}

	free(block->text);
	free(block);
}

static void ctio_destroy_block_list(list* blocks) {
	if (blocks == NULL) {
		return;
	}

	for (int i = 0; i < blocks->length; i++) {
		ctio_destroy_block(list_get(blocks, i));
	}
	list_destroy(blocks);
}

static const char* ctio_trim_leading(const char* text) {
	if (text == NULL) {
		return NULL;
	}

	while (*text != '\0' && isspace((unsigned char)*text)) {
		text++;
	}

	return text;
}

static int ctio_starts_with(const char* text, const char* prefix) {
	size_t prefix_length = 0;

	if (text == NULL || prefix == NULL) {
		return 0;
	}

	prefix_length = strlen(prefix);
	return strncmp(text, prefix, prefix_length) == 0;
}

static void ctio_copy_trimmed_text(char output[], size_t output_size, const char* text) {
	size_t start_idx = 0;
	size_t end_idx = 0;
	size_t text_len = 0;
	size_t length = 0;
	size_t i = 0;
	const char* trimmed = NULL;

	if (output == NULL || output_size == 0) {
		return;
	}

	output[0] = '\0';
	if (text == NULL) {
		return;
	}

	trimmed = ctio_trim_leading(text);
	text_len = strlen(trimmed);
	end_idx = text_len;
	while (end_idx > 0 && isspace((unsigned char)trimmed[end_idx - 1])) {
		end_idx--;
	}

	length = end_idx;
	if (length >= output_size) {
		length = output_size - 1;
	}

	for (i = 0; i < length; i++) {
		output[i] = trimmed[i];
	}
	output[length] = '\0';
}

static size_t ctio_buf_append(char buf[], size_t buf_size, size_t current_length, const char* text) {
	size_t text_len = 0;
	size_t i = 0;

	if (text == NULL) {
		return current_length;
	}

	text_len = strlen(text);

	if (current_length + text_len >= buf_size) {
		// Return the sentinel size; callers turn this into a link error.
		return buf_size;
	}

	for (i = 0; i < text_len && current_length < buf_size - 1; i++) {
		buf[current_length] = text[i];
		current_length++;
	}
	buf[current_length] = '\0';
	return current_length;
}



static int ctio_compute_brace_delta(const char* line) {
	int in_string = 0;
	int delta = 0;
	size_t i = 0;

	if (line == NULL) {
		return 0;
	}

	for (i = 0; line[i] != '\0'; i++) {
		// Ignore braces in strings and IL comments when finding class block ends.
		if (in_string == 0 && line[i] == '/' && line[i + 1] == '/') {
			break;
	}

	if (line[i] == '"' && (i == 0 || line[i - 1] != '\\')) {
			in_string = in_string == 0 ? 1 : 0;
			continue;
		}

		if (in_string != 0) {
			continue;
		}

		if (line[i] == '{') {
			delta++;
		}
		else if (line[i] == '}') {
			delta--;
		}
	}

	return delta;
}

static int ctio_line_has_closing_brace(const char* line) {
	int in_string = 0;
	size_t i = 0;

	if (line == NULL) {
		return 0;
	}

	for (i = 0; line[i] != '\0'; i++) {
		if (in_string == 0 && line[i] == '/' && line[i + 1] == '/') {
			break;
	}

	if (line[i] == '"' && (i == 0 || line[i - 1] != '\\')) {
			in_string = in_string == 0 ? 1 : 0;
			continue;
		}

		if (in_string != 0) {
			continue;
		}

		if (line[i] == '}') {
			return 1;
		}
	}

	return 0;
}

static int ctio_extract_class_name(const char* line, char name[], size_t name_size) {
	size_t end_idx = 0;
	size_t start_idx = 0;
	size_t length = 0;
	size_t i = 0;
	size_t line_len = 0;
	size_t extends_idx = 0;
	size_t brace_idx = 0;
	int found_extends = 0;
	int found_brace = 0;
	const char* extends_text = " extends ";
	size_t extends_len = strlen(" extends ");

	if (line == NULL || name == NULL || name_size == 0) {
		return 0;
	}

	name[0] = '\0';
	line_len = strlen(line);

	for (i = 0; i + extends_len <= line_len; i++) {
		size_t j = 0;
		int matches = 1;
		for (j = 0; j < extends_len; j++) {
			if (line[i + j] != extends_text[j]) {
				matches = 0;
				break;
			}
		}
		if (matches == 1) {
			extends_idx = i;
			found_extends = 1;
			break;
		}
	}

	for (i = 0; i < line_len; i++) {
		if (line[i] == '{') {
			brace_idx = i;
			found_brace = 1;
			break;
		}
	}

	if (found_extends == 1) {
		end_idx = extends_idx;
	}
	else if (found_brace == 1) {
		end_idx = brace_idx;
	}
	else {
		end_idx = line_len;
	}

	while (end_idx > 0 && isspace((unsigned char)line[end_idx - 1])) {
		end_idx--;
	}

	start_idx = end_idx;
	while (start_idx > 0 && isspace((unsigned char)line[start_idx - 1]) == 0) {
		start_idx--;
	}

	length = end_idx - start_idx;
	if (length == 0 || length >= name_size) {
		return 0;
	}

	for (i = 0; i < length; i++) {
		name[i] = line[start_idx + i];
	}
	name[length] = '\0';
	return 1;
}

static int ctio_extract_method_parts(
	const char* line,
	char method_name[],
	size_t method_name_size,
	char return_type[],
	size_t return_type_size,
	char params[],
	size_t params_size) {
	size_t open_idx = 0;
	size_t close_idx = 0;
	size_t name_end_idx = 0;
	size_t name_start_idx = 0;
	size_t return_end_idx = 0;
	size_t return_start_idx = 0;
	size_t length = 0;
	size_t i = 0;
	size_t line_len = 0;
	int found_open = 0;
	int found_close = 0;

	if (line == NULL || method_name == NULL || return_type == NULL || params == NULL ||
		method_name_size == 0 || return_type_size == 0 || params_size == 0) {
		return 0;
	}

	method_name[0] = '\0';
	return_type[0] = '\0';
	params[0] = '\0';

	line_len = strlen(line);
	for (i = 0; i < line_len; i++) {
		if (line[i] == '(') {
			open_idx = i;
			found_open = 1;
			break;
		}
	}
	for (i = line_len; i > 0; i--) {
		if (line[i - 1] == ')') {
			close_idx = i - 1;
			found_close = 1;
			break;
		}
	}
	if (found_open == 0 || found_close == 0 || close_idx < open_idx) {
		return 0;
	}

	name_end_idx = open_idx;
	while (name_end_idx > 0 && isspace((unsigned char)line[name_end_idx - 1])) {
		name_end_idx--;
	}

	name_start_idx = name_end_idx;
	while (name_start_idx > 0 && isspace((unsigned char)line[name_start_idx - 1]) == 0) {
		name_start_idx--;
	}

	length = name_end_idx - name_start_idx;
	if (length == 0 || length >= method_name_size) {
		return 0;
	}
	for (i = 0; i < length; i++) {
		method_name[i] = line[name_start_idx + i];
	}
	method_name[length] = '\0';

	return_end_idx = name_start_idx;
	while (return_end_idx > 0 && isspace((unsigned char)line[return_end_idx - 1])) {
		return_end_idx--;
	}

	return_start_idx = return_end_idx;
	while (return_start_idx > 0 && isspace((unsigned char)line[return_start_idx - 1]) == 0) {
		return_start_idx--;
	}

	length = return_end_idx - return_start_idx;
	if (length > 0) {
		if (length >= return_type_size) {
			length = return_type_size - 1;
		}
		for (i = 0; i < length; i++) {
			return_type[i] = line[return_start_idx + i];
		}
		return_type[length] = '\0';
	}

	length = close_idx - open_idx - 1;
	if (length > 0) {
		if (length >= params_size) {
			length = params_size - 1;
		}
		for (i = 0; i < length; i++) {
			params[i] = line[open_idx + 1 + i];
		}
		params[length] = '\0';
	}

	return 1;
}

static int ctio_extract_method_name(const char* line, char name[], size_t name_size) {
	char return_type[64] = { 0 };
	char params[256] = { 0 };

	return ctio_extract_method_parts(
		line,
		name,
		name_size,
		return_type,
		sizeof(return_type),
		params,
		sizeof(params));
}

static int ctio_extract_field_name(const char* line, char name[], size_t name_size) {
	size_t end_idx = 0;
	size_t start_idx = 0;
	size_t length = 0;
	size_t i = 0;
	size_t line_len = 0;

	if (line == NULL || name == NULL || name_size == 0) {
		return 0;
	}

	name[0] = '\0';
	line_len = strlen(line);

	// strip trailing IL comment (// ...) before extracting the field name
	end_idx = line_len;
	for (i = 0; i + 1 < line_len; i++) {
		if (line[i] == '/' && line[i + 1] == '/') {
			end_idx = i;
			break;
		}
	}

	// strip trailing initializer (= value) before extracting the field name
	{
		size_t eq_idx = end_idx;
		for (i = 0; i < end_idx; i++) {
			if (line[i] == '=') {
				eq_idx = i;
				break;
			}
		}
		if (eq_idx < end_idx) {
			end_idx = eq_idx;
		}
	}

	while (end_idx > 0 && isspace((unsigned char)line[end_idx - 1])) {
		end_idx--;
	}
	while (end_idx > 0 && line[end_idx - 1] == '\r') {
		end_idx--;
	}

	start_idx = end_idx;
	while (start_idx > 0 && isspace((unsigned char)line[start_idx - 1]) == 0) {
		start_idx--;
	}

	if (start_idx < end_idx && line[start_idx] == '\'') {
		start_idx++;
		if (end_idx > start_idx && line[end_idx - 1] == '\'') {
			end_idx--;
		}
	}

	length = end_idx - start_idx;
	if (length == 0 || length >= name_size) {
		return 0;
	}

	for (i = 0; i < length; i++) {
		name[i] = line[start_idx + i];
	}
	name[length] = '\0';
	return 1;
}

static int ctio_add_unique_block(list* blocks, ctio_text_block* candidate, const char* block_kind) {
	if (blocks == NULL || candidate == NULL || block_kind == NULL) {
		return 0;
	}

	for (int i = 0; i < blocks->length; i++) {
		ctio_text_block* existing = (ctio_text_block*)list_get(blocks, i);
		if (existing == NULL) {
			continue;
		}

		if (strcmp(existing->name, candidate->name) != 0) {
			continue;
		}

		if (strcmp(existing->text, candidate->text) == 0) {
			ctio_destroy_block(candidate);
			return 1;
		}

		printf("err: conflicting linked %s '%s' from %s\n",
			block_kind,
			candidate->name,
			candidate->source_path);
		if (strcmp(block_kind, "method") == 0 || strcmp(block_kind, "field") == 0) {
			printf("err: duplicate private/static name mangling is not implemented yet for this symbol\n");
		}
		ctio_destroy_block(candidate);
		return 0;
	}

	if (list_add(blocks, candidate) != 0) {
		ctio_destroy_block(candidate);
		return 0;
	}
	return 1;
}

static int ctio_collect_block_text(
	const char* text,
	const char* source_path,
	const char* start_token,
	list* blocks,
	const char* block_kind,
	int extract_mode) {
	const char* cursor = NULL;
	char line[1024];
	int in_block = 0;
	int brace_depth = 0;
	char current_name[128] = { 0 };
	char header_line[512] = { 0 };
	size_t text_len = 0;
	size_t cursor_idx = 0;
	size_t block_length = 0;

	if (text == NULL || start_token == NULL || blocks == NULL || block_kind == NULL) {
		return 0;
	}

	// Use indexes rather than moving char* cursors; this path is self-compile sensitive.
	text_len = strlen(text);
	while (cursor_idx < text_len) {
		size_t next_idx = cursor_idx;
		int found_next_line = 0;
		size_t line_length = 0;
		size_t line_end_idx = 0;
		const char* trimmed = NULL;
		int extract_ok = 0;

		while (next_idx < text_len) {
			if (text[next_idx] == '\n') {
				found_next_line = 1;
				break;
			}
			next_idx++;
		}

		if (found_next_line == 1) {
			line_end_idx = next_idx + 1;
		}
		else {
			line_end_idx = text_len;
		}

		line_length = line_end_idx - cursor_idx;
		if (line_length >= sizeof(line)) {
			line_length = sizeof(line) - 1;
		}
		for (size_t line_i = 0; line_i < line_length; line_i++) {
			line[line_i] = text[cursor_idx + line_i];
		}
		line[line_length] = '\0';
		trimmed = ctio_trim_leading(line);

		if (in_block == 0 && ctio_starts_with(trimmed, start_token) == 1) {
			current_name[0] = '\0';
			header_line[0] = '\0';
			if (extract_mode == 0) {
				extract_ok = ctio_extract_class_name(trimmed, current_name, sizeof(current_name));
			}
			else {
				extract_ok = ctio_extract_method_name(trimmed, current_name, sizeof(current_name));
			}
			if (extract_ok != 1) {
				printf("err: failed to parse linked %s name from %s\n", block_kind, source_path);
				return 0;
			}

			strcpy_s(header_line, sizeof(header_line), trimmed);
			in_block = 1;
			brace_depth = 0;
			block_length = 0;
			ctio_collect_block_buf[0] = '\0';
		}

		if (in_block != 0) {
			ctio_text_block* block = NULL;
			int saw_closing_brace = 0;
			int saw_method_footer = 0;

			block_length = ctio_buf_append(ctio_collect_block_buf, sizeof(ctio_collect_block_buf), block_length, line);
			if (block_length == sizeof(ctio_collect_block_buf)) {
				printf("err: linked %s block from %s exceeds buffer capacity\n", block_kind, source_path);
				return 0;
			}

			brace_depth += ctio_compute_brace_delta(line);
			saw_closing_brace = ctio_line_has_closing_brace(line);
			if (extract_mode == 1 && trimmed[0] == '}') {
				saw_method_footer = 1;
			}

			if ((extract_mode == 1 && saw_method_footer != 0) ||
				(extract_mode != 1 && brace_depth <= 0 && saw_closing_brace != 0)) {
				block = (ctio_text_block*)malloc(sizeof(ctio_text_block));
				if (block == NULL) {
					return 0;
				}

				memset(block, 0, sizeof(ctio_text_block));
				strcpy_s(block->name, sizeof(block->name), current_name);
				strcpy_s(block->source_path, sizeof(block->source_path), source_path);
				strcpy_s(block->header_line, sizeof(block->header_line), header_line);
				block->text = (char*)malloc(block_length + 1);
				if (block->text == NULL) {
					free(block);
					return 0;
				}
				strncpy_s(block->text, block_length + 1, ctio_collect_block_buf, block_length);

				if (ctio_add_unique_block(blocks, block, block_kind) != 1) {
					return 0;
				}

				in_block = 0;
				brace_depth = 0;
				block_length = 0;
				ctio_collect_block_buf[0] = '\0';
			}
		}

		if (found_next_line == 0) {
			break;
		}
		cursor_idx = line_end_idx;
	}

	return 1;
}

static int ctio_collect_field_text(const char* text, const char* source_path, list* fields) {
	size_t text_len = 0;
	size_t cursor_idx = 0;
	char line[1024];

	if (text == NULL || source_path == NULL || fields == NULL) {
		return 0;
	}

	text_len = strlen(text);
	while (cursor_idx < text_len) {
		size_t next_idx = cursor_idx;
		int found_next_line = 0;
		size_t line_length = 0;
		const char* trimmed = NULL;

		while (next_idx < text_len) {
			if (text[next_idx] == '\n') {
				found_next_line = 1;
				break;
			}
			next_idx++;
		}

		if (found_next_line == 1) {
			line_length = next_idx + 1 - cursor_idx;
		}
		else {
			line_length = text_len - cursor_idx;
		}

		if (line_length >= sizeof(line)) {
			line_length = sizeof(line) - 1;
		}
		for (size_t line_i = 0; line_i < line_length; line_i++) {
			line[line_i] = text[cursor_idx + line_i];
		}
		line[line_length] = '\0';
		trimmed = ctio_trim_leading(line);

		if (ctio_starts_with(trimmed, ".field") == 1) {
			ctio_text_block* field = (ctio_text_block*)malloc(sizeof(ctio_text_block));
			if (field == NULL) {
				return 0;
			}

			memset(field, 0, sizeof(ctio_text_block));
			if (ctio_extract_field_name(trimmed, field->name, sizeof(field->name)) != 1) {
				free(field);
				printf("err: failed to parse linked field name from %s\n", source_path);
				return 0;
			}

			strcpy_s(field->source_path, sizeof(field->source_path), source_path);
			strcpy_s(field->header_line, sizeof(field->header_line), trimmed);
			field->text = (char*)malloc(line_length + 1);
			if (field->text == NULL) {
				free(field);
				return 0;
			}
			strncpy_s(field->text, line_length + 1, line, line_length);

			if (ctio_add_unique_block(fields, field, "field") != 1) {
				return 0;
			}
		}

		if (found_next_line == 0) {
			break;
		}
		cursor_idx = next_idx + 1;
	}

	return 1;
}

static ctio_section ctio_parse_section_name(const char* line) {
	char section_name[64] = { 0 };
	const char* marker = NULL;

	if (line == NULL) {
		return ctio_section_none;
	}

	if (line[0] != ';') {
		return ctio_section_none;
	}

	marker = strstr(line, "ctio-section:");
	if (marker == NULL) {
		return ctio_section_none;
	}

	marker += strlen("ctio-section:");
	ctio_copy_trimmed_text(section_name, sizeof(section_name), marker);

	if (strcmp(section_name, "types") == 0) {
		return ctio_section_types;
	}
	else if (strcmp(section_name, "globals") == 0) {
		return ctio_section_globals;
	}
	else if (strcmp(section_name, "init") == 0) {
		return ctio_section_init;
	}
	else if (strcmp(section_name, "methods") == 0) {
		return ctio_section_methods;
	}

	return ctio_section_none;
}

static int ctio_parse_object_file(const char* path, ctio_object_sections* sections) {
	FILE* input = NULL;
	char line[1024];
	ctio_section current_section = ctio_section_none;
	int found_magic = 0;
	size_t buf_capacity = CTIO_OBJECT_SECTION_BUFFER_CAPACITY;
	size_t types_length = 0;
	size_t globals_length = 0;
	size_t init_length = 0;
	size_t methods_length = 0;

	if (path == NULL || sections == NULL) {
		return 0;
	}

	memset(sections, 0, sizeof(ctio_object_sections));
	input = fopen(path, "rb");
	if (input == NULL) {
		printf("err: failed to open ctio object %s\n", path);
		return 0;
	}

	ctio_types_buf[0] = '\0';
	ctio_globals_buf[0] = '\0';
	ctio_init_buf[0] = '\0';
	ctio_methods_buf[0] = '\0';

	while (fgets(line, sizeof(line), input) != NULL) {
		const char* trimmed = ctio_trim_leading(line);
		const char* module_marker = NULL;

		if (ctio_starts_with(trimmed, "; CTIO/1") == 1) {
			found_magic = 1;
			continue;
		}

		module_marker = (trimmed[0] == ';') ? strstr(trimmed, "ctio-module:") : NULL;
		if (module_marker != NULL) {
			module_marker += strlen("ctio-module:");
			ctio_copy_trimmed_text(sections->module_name, sizeof(sections->module_name), module_marker);
			continue;
		}

		{
			ctio_section parsed_section = ctio_parse_section_name(trimmed);
			if (parsed_section != ctio_section_none) {
				current_section = parsed_section;
				continue;
			}
		}

		switch (current_section) {
		case ctio_section_types:
			types_length = ctio_buf_append(ctio_types_buf, buf_capacity, types_length, line);
			break;
		case ctio_section_globals:
			globals_length = ctio_buf_append(ctio_globals_buf, buf_capacity, globals_length, line);
			break;
		case ctio_section_init:
			init_length = ctio_buf_append(ctio_init_buf, buf_capacity, init_length, line);
			break;
		case ctio_section_methods:
			methods_length = ctio_buf_append(ctio_methods_buf, buf_capacity, methods_length, line);
			break;
		default:
			// Ignore text before the first CTIO section marker.
			break;
		}

		if (types_length == buf_capacity ||
			globals_length == buf_capacity ||
			init_length == buf_capacity ||
			methods_length == buf_capacity) {
			printf("err: ctio object section in %s exceeds buffer capacity\n", path);
			fclose(input);
			return 0;
		}
	}

	fclose(input);

	if (found_magic != 1) {
		printf("err: %s is not a CTIO/1 object file\n", path);
		return 0;
	}

	if (types_length > 0) {
		sections->types_text = (char*)malloc(types_length + 1);
		if (sections->types_text != NULL) {
			strncpy_s(sections->types_text, types_length + 1, ctio_types_buf, types_length);
		}
	}
	if (globals_length > 0) {
		sections->globals_text = (char*)malloc(globals_length + 1);
		if (sections->globals_text != NULL) {
			strncpy_s(sections->globals_text, globals_length + 1, ctio_globals_buf, globals_length);
		}
	}
	if (init_length > 0) {
		sections->init_text = (char*)malloc(init_length + 1);
		if (sections->init_text != NULL) {
			strncpy_s(sections->init_text, init_length + 1, ctio_init_buf, init_length);
		}
	}
	if (methods_length > 0) {
		sections->methods_text = (char*)malloc(methods_length + 1);
		if (sections->methods_text != NULL) {
			strncpy_s(sections->methods_text, methods_length + 1, ctio_methods_buf, methods_length);
		}
	}

	if (sections->module_name[0] == '\0') {
		strcpy_s(sections->module_name, sizeof(sections->module_name), "module");
	}

	return 1;
}

static int ctio_append_text_file(FILE* output, const char* source_path) {
	FILE* source = NULL;
	char buffer[4096];

	if (output == NULL || source_path == NULL || source_path[0] == '\0') {
		return 0;
	}

	source = fopen(source_path, "rb");
	if (source == NULL) {
		printf("err: failed to open %s\n", source_path);
		return 0;
	}

	while (fgets(buffer, sizeof(buffer), source) != NULL) {
		if (fputs(buffer, output) < 0) {
			fclose(source);
			return 0;
		}
	}

	fclose(source);
	return 1;
}

static void ctio_emit_linked_header(FILE* output, int emit_entrypoint) {
	fprintf(output, ".assembly extern mscorlib\n");
	fprintf(output, "{\n");
	fprintf(output, "  .publickeytoken = (B7 7A 5C 56 19 34 E0 89 )\n");
	fprintf(output, "  .ver 4:0:0:0\n");
	fprintf(output, "}\n\n");
	fprintf(output, ".assembly ctoil_linked\n");
	fprintf(output, "{\n");
	fprintf(output, "}\n");
	fprintf(output, ".module ctoil_linked.%s\n\n", emit_entrypoint == 1 ? "exe" : "dll");
}

static int ctio_emit_entrypoint_bridge(FILE* output, const ctio_text_block* main_method) {
	char return_type[64] = { 0 };
	char method_name[128] = { 0 };
	char params[256] = { 0 };
	char param_signature[64] = { 0 };
	int expects_argc = 0;
	int expects_argv = 0;
	int param_count = 0;

	if (output == NULL || main_method == NULL) {
		return 0;
	}

	if (ctio_extract_method_parts(main_method->header_line,
		method_name, sizeof(method_name),
		return_type, sizeof(return_type),
		params, sizeof(params)) != 1) {
		return 0;
	}

	if (strcmp(method_name, "main") != 0) {
		return 0;
	}

	// The linked executable always exposes managed Main(string[] args), then adapts
	// to whichever supported C main signature the object file defined.
	if (params[0] != '\0') {
		param_count = 1;
		for (int i = 0; params[i] != '\0'; i++) {
			if (params[i] == ',') {
				param_count++;
			}
		}
	}

	if (param_count == 0) {
		param_signature[0] = '\0';
	}
	else if (param_count == 1 && strstr(params, "string[]") != NULL) {
		expects_argv = 1;
		strcpy_s(param_signature, sizeof(param_signature), "string[]");
	}
	else if (param_count == 1 && strstr(params, "int32") != NULL) {
		expects_argc = 1;
		strcpy_s(param_signature, sizeof(param_signature), "int32");
	}
	else if (param_count == 2 &&
		strstr(params, "int32") != NULL &&
		strstr(params, "string[]") != NULL) {
		expects_argc = 1;
		expects_argv = 1;
		strcpy_s(param_signature, sizeof(param_signature), "int32, string[]");
	}
	else {
		printf("err: linked main has an unsupported signature: %s\n", params);
		return 0;
	}

	fprintf(output, "  .method public hidebysig static int32 Main(string[] args) cil managed {\n");
	fprintf(output, "    .entrypoint\n");
	fprintf(output, "    .maxstack 64\n");
	fprintf(output, "    .locals init (string[] argv)\n");
	fprintf(output, "    call string[] [mscorlib]System.Environment::GetCommandLineArgs()\n");
	fprintf(output, "    stloc argv\n");
	if (expects_argc == 1) {
		fprintf(output, "    ldloc argv\n");
		fprintf(output, "    ldlen\n");
		fprintf(output, "    conv.i4\n");
	}
	if (expects_argv == 1) {
		fprintf(output, "    ldloc argv\n");
	}
	if (strcmp(return_type, "void") == 0) {
		fprintf(output, "    call void Global::main(%s)\n", param_signature);
		fprintf(output, "    ldc.i4.0\n");
	}
	else {
		fprintf(output, "    call %s Global::main(%s)\n", return_type, param_signature);
		if (strcmp(return_type, "int32") != 0 && strcmp(return_type, "int") != 0 && strcmp(return_type, "uint32") != 0) {
			fprintf(output, "    conv.i4\n");
		}
	}
	fprintf(output, "    ret\n");
	fprintf(output, "  } // end of method Main\n\n");
	return 1;
}

int ctio_link_files_to_file(const char* input_paths[], int input_count, const char* pal_path, FILE* output) {
	list* type_blocks = NULL;
	list* field_blocks = NULL;
	list* init_blocks = NULL;
	list* method_blocks = NULL;
	ctio_text_block* main_method = NULL;
	int has_entrypoint = 0;

	if (input_paths == NULL || input_count <= 0 || output == NULL) {
		return 0;
	}

	type_blocks = list_create(input_count * 4 + 8);
	field_blocks = list_create(input_count * 8 + 8);
	init_blocks = list_create(input_count * 4 + 8);
	method_blocks = list_create(input_count * 16 + 8);
	if (type_blocks == NULL || field_blocks == NULL || init_blocks == NULL || method_blocks == NULL) {
		ctio_destroy_block_list(type_blocks);
		ctio_destroy_block_list(field_blocks);
		ctio_destroy_block_list(init_blocks);
		ctio_destroy_block_list(method_blocks);
		return 0;
	}

	for (int i = 0; i < input_count; i++) {
		ctio_object_sections sections;

		// Each object contributes independent blocks; duplicates must be byte-identical.
		if (ctio_parse_object_file(input_paths[i], &sections) != 1) {
			ctio_destroy_block_list(type_blocks);
			ctio_destroy_block_list(field_blocks);
			ctio_destroy_block_list(init_blocks);
			ctio_destroy_block_list(method_blocks);
			return 0;
		}

		if (sections.types_text != NULL &&
			ctio_collect_block_text(sections.types_text, input_paths[i], ".class", type_blocks, "type", 0) != 1) {
			ctio_free_sections(&sections);
			ctio_destroy_block_list(type_blocks);
			ctio_destroy_block_list(field_blocks);
			ctio_destroy_block_list(init_blocks);
			ctio_destroy_block_list(method_blocks);
			return 0;
		}

		if (sections.globals_text != NULL &&
			ctio_collect_field_text(sections.globals_text, input_paths[i], field_blocks) != 1) {
			ctio_free_sections(&sections);
			ctio_destroy_block_list(type_blocks);
			ctio_destroy_block_list(field_blocks);
			ctio_destroy_block_list(init_blocks);
			ctio_destroy_block_list(method_blocks);
			return 0;
		}

		if (sections.init_text != NULL &&
			ctio_collect_block_text(sections.init_text, input_paths[i], ".method", init_blocks, "method", 1) != 1) {
			ctio_free_sections(&sections);
			ctio_destroy_block_list(type_blocks);
			ctio_destroy_block_list(field_blocks);
			ctio_destroy_block_list(init_blocks);
			ctio_destroy_block_list(method_blocks);
			return 0;
		}

		if (sections.methods_text != NULL &&
			ctio_collect_block_text(sections.methods_text, input_paths[i], ".method", method_blocks, "method", 1) != 1) {
			ctio_free_sections(&sections);
			ctio_destroy_block_list(type_blocks);
			ctio_destroy_block_list(field_blocks);
			ctio_destroy_block_list(init_blocks);
			ctio_destroy_block_list(method_blocks);
			return 0;
		}

		ctio_free_sections(&sections);
	}

	for (int i = 0; i < method_blocks->length; i++) {
		ctio_text_block* method = (ctio_text_block*)list_get(method_blocks, i);
		if (method == NULL) {
			continue;
		}

		if (strcmp(method->name, "Main") == 0) {
			printf("err: linked CTIO input already defines Main; that name is reserved for the final entrypoint bridge\n");
			ctio_destroy_block_list(type_blocks);
			ctio_destroy_block_list(field_blocks);
			ctio_destroy_block_list(init_blocks);
			ctio_destroy_block_list(method_blocks);
			return 0;
		}

		if (strcmp(method->name, "main") == 0) {
			if (main_method != NULL) {
				printf("err: multiple linked translation units define main\n");
				ctio_destroy_block_list(type_blocks);
				ctio_destroy_block_list(field_blocks);
				ctio_destroy_block_list(init_blocks);
				ctio_destroy_block_list(method_blocks);
				return 0;
			}
			main_method = method;
			has_entrypoint = 1;
		}
	}

	ctio_emit_linked_header(output, has_entrypoint);

	for (int i = 0; i < type_blocks->length; i++) {
		ctio_text_block* block = (ctio_text_block*)list_get(type_blocks, i);
		if (block != NULL && block->text != NULL) {
			fputs(block->text, output);
			if (block->text[0] != '\0' && block->text[strlen(block->text) - 1] != '\n') {
				fputc('\n', output);
			}
			fputc('\n', output);
		}
	}

	if (pal_path != NULL && pal_path[0] != '\0') {
		if (ctio_append_text_file(output, pal_path) != 1) {
			ctio_destroy_block_list(type_blocks);
			ctio_destroy_block_list(field_blocks);
			ctio_destroy_block_list(init_blocks);
			ctio_destroy_block_list(method_blocks);
			return 0;
		}
		fputc('\n', output);
	}

	fprintf(output, ".class public abstract auto ansi sealed beforefieldinit Global extends [mscorlib]System.Object {\n");

	for (int i = 0; i < field_blocks->length; i++) {
		ctio_text_block* field = (ctio_text_block*)list_get(field_blocks, i);
		if (field != NULL && field->text != NULL) {
			fputs(field->text, output);
			if (field->text[0] != '\0' && field->text[strlen(field->text) - 1] != '\n') {
				fputc('\n', output);
			}
		}
	}
	if (field_blocks->length > 0) {
		fputc('\n', output);
	}

	fprintf(output, "  .method public hidebysig specialname rtspecialname static void .cctor() cil managed {\n");
	fprintf(output, "    .maxstack 64\n");
	for (int i = 0; i < init_blocks->length; i++) {
		ctio_text_block* init = (ctio_text_block*)list_get(init_blocks, i);
		if (init != NULL) {
			fprintf(output, "    call void Global::%s()\n", init->name);
		}
	}
	fprintf(output, "    ret\n");
	fprintf(output, "  } // end of method .cctor\n\n");

	for (int i = 0; i < init_blocks->length; i++) {
		ctio_text_block* init = (ctio_text_block*)list_get(init_blocks, i);
		if (init != NULL && init->text != NULL) {
			fputs(init->text, output);
			if (init->text[0] != '\0' && init->text[strlen(init->text) - 1] != '\n') {
				fputc('\n', output);
			}
			fputc('\n', output);
		}
	}

	for (int i = 0; i < method_blocks->length; i++) {
		ctio_text_block* method = (ctio_text_block*)list_get(method_blocks, i);
		if (method != NULL && method->text != NULL) {
			fputs(method->text, output);
			if (method->text[0] != '\0' && method->text[strlen(method->text) - 1] != '\n') {
				fputc('\n', output);
			}
			fputc('\n', output);
		}
	}

	if (has_entrypoint == 1 && ctio_emit_entrypoint_bridge(output, main_method) != 1) {
		ctio_destroy_block_list(type_blocks);
		ctio_destroy_block_list(field_blocks);
		ctio_destroy_block_list(init_blocks);
		ctio_destroy_block_list(method_blocks);
		return 0;
	}

	fprintf(output, "} //end of class Global\n");

	ctio_destroy_block_list(type_blocks);
	ctio_destroy_block_list(field_blocks);
	ctio_destroy_block_list(init_blocks);
	ctio_destroy_block_list(method_blocks);
	return 1;
}

int ctio_link_files_to_path(const char* input_paths[], int input_count, const char* pal_path, const char* output_path) {
	FILE* output = NULL;
	int ret = 0;

	if (output_path == NULL || output_path[0] == '\0') {
		printf("err: missing ctio link output path\n");
		return 0;
	}

	output = fopen(output_path, "wb");
	if (output == NULL) {
		printf("err: failed to open ctio link output %s\n", output_path);
		return 0;
	}

	ret = ctio_link_files_to_file(input_paths, input_count, pal_path, output);

	if (output != NULL) {
		fclose(output);
	}

	return ret;
}



