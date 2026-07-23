#include "tokenizer.h"
#include "preprocessor.h"
#include "tokens.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include "malloc_tracked.h"

#ifndef EOF
#define EOF -1
#endif
#ifndef SEEK_SET
#define SEEK_SET 0
#endif
#ifndef SEEK_END
#define SEEK_END 2
#endif

tokens SwitchToKeyword(tokenizer_token* token);

// Last active token lets diagnostics emitted through tokenizer_printf still get
// file/line context even when helper code does not receive a token pointer.
static tokenizer_token* g_active_token = NULL;

static void tokenizer_set_active(tokenizer_token* token) {
	if (token != NULL) {
		g_active_token = token;
	}
}

static void tokenizer_trim_diagnostic_message(char message[]) {
	if (message == NULL) return;

	int start = 0;
	int len = (int)strlen(message);
	while (start < len && (message[start] == ' ' || message[start] == '\t')) {
		start++;
	}
	if (start > 0) {
		int i = 0;
		for (i = 0; i + start < len; i++) {
			message[i] = message[i + start];
		}
		len = i;
		message[len] = '\0';
	}
	while (len > 0 && (message[len - 1] == '\n' || message[len - 1] == '\r')) {
		len--;
		message[len] = '\0';
	}
}

static const char* tokenizer_display_text(const tokenizer_token* token) {
	if (token == NULL) return "<unknown>";
	if (token->token == END_OF_FILE) return "<end-of-file>";
	if (token->text[0] == '\0') return "<empty>";
	return token->text;
}

static void tokenizer_get_line_bounds(
	const tokenizer_token* token,
	int target_line,
	const char** line_start,
	const char** line_end) {
	if (token == NULL || token->internal_source == NULL || target_line <= 0) {
		*line_start = NULL;
		*line_end = NULL;
		return;
	}
	*line_start = NULL;
	*line_end = NULL;

	const char* start = token->internal_source;
	const char* cursor = token->internal_source;
	int current_line = 1;

	while (*cursor != '\0' && current_line < target_line) {
		if (*cursor == '\n') {
			current_line++;
			start = cursor + 1;
		}
		cursor++;
	}

	const char* end = start;
	while (*end != '\0' && *end != '\n' && *end != '\r') {
		end++;
	}

	*line_start = start;
	*line_end = end;
}

static void tokenizer_print_source_excerpt(FILE* stream, const tokenizer_token* token) {
	if (stream == NULL || token == NULL || token->line <= 0) return;

	const char* line_start = NULL;
	const char* line_end = NULL;
	tokenizer_get_line_bounds(token, token->line, &line_start, &line_end);
	if (line_start == NULL || line_end == NULL || line_end < line_start) return;

	fprintf(stream, "  |\n");
	fprintf(stream, "%4d | ", token->line);
	fwrite(line_start, 1, (size_t)(line_end - line_start), stream);
	fputc('\n', stream);
	fprintf(stream, "     | ");

	int column = token->column;
	if (column < 1) column = 1;

	const char* cursor = line_start;
	for (int current_column = 1; cursor < line_end && current_column < column; cursor++, current_column++) {
		fputc(*cursor == '\t' ? '\t' : ' ', stream);
	}

	fputc('^', stream);

	const char* near_text = tokenizer_display_text(token);
	if (near_text != NULL && near_text[0] != '\0' && near_text[0] != '<') {
		size_t underline_width = strlen(near_text);
		for (size_t i = 1; i < underline_width && cursor + i < line_end; i++) {
			fputc('~', stream);
		}
	}
	fputc('\n', stream);

	fprintf(stream, "     = near token: '%s'\n", near_text);
}

static void tokenizer_vdiagnostic(tokenizer_token* token, const char* severity, const char* format, va_list args) {
	char message[2048];
	message[0] = '\0';

#if defined(_MSC_VER)
	vsnprintf_s(message, sizeof(message), _TRUNCATE, format, args);
#else
	vsnprintf(message, sizeof(message), format, args);
#endif

	tokenizer_trim_diagnostic_message(message);

	tokenizer_token* active_token = token != NULL ? token : g_active_token;
	const char* effective_severity = severity != NULL ? severity : "error";

	if (active_token != NULL &&
		strcmp(effective_severity, "error") == 0 &&
		active_token->diagnostics_emitted > 0 &&
		strncmp(message, "failed to ", 10) == 0) {
		effective_severity = "note";
	}

	if (active_token != NULL &&
		active_token->file_name != NULL &&
		active_token->line > 0 &&
		active_token->column > 0) {
		fprintf(stderr,
			"%s(%d,%d): %s: %s\n",
			active_token->file_name,
			active_token->line,
			active_token->column,
			effective_severity,
			message);
		if (strcmp(effective_severity, "error") == 0) {
			tokenizer_print_source_excerpt(stderr, active_token);
		}
	}
	else {
		fprintf(stderr, "%s: %s\n", effective_severity, message);
	}

	if (active_token != NULL) {
		active_token->diagnostics_emitted++;
	}
}

int tokenizer_printf(const char* format, ...) {
	if (format == NULL) return 0;

	const char* severity = NULL;
	const char* message_format = format;
	if (strncmp(format, "err:", 4) == 0) {
		severity = "error";
		message_format = format + 4;
	}
	else if (strncmp(format, "warn:", 5) == 0) {
		severity = "warning";
		message_format = format + 5;
	}
	else if (strncmp(format, "warning:", 8) == 0) {
		severity = "warning";
		message_format = format + 8;
	}

	va_list args;
	va_start(args, format);

	if (severity != NULL) {
		while (*message_format == ' ' || *message_format == '\t') {
			message_format++;
		}
		tokenizer_vdiagnostic(NULL, severity, message_format, args);
		va_end(args);
		return 0;
	}

	int result = vprintf(format, args);
	va_end(args);
	return result;
}

void tokenizer_error(tokenizer_token* token, const char* format, ...) {
	if (format == NULL) return;

	const char* message_format = format;
	if (strncmp(format, "err:", 4) == 0) {
		message_format = format + 4;
	}
	while (*message_format == ' ' || *message_format == '\t') {
		message_format++;
	}

	va_list args;
	va_start(args, format);
	tokenizer_vdiagnostic(token, "error", message_format, args);
	va_end(args);
}

int tokenizer_has_reported_error(tokenizer_token* token) {
	if (token == NULL) return 0;
	return token->diagnostics_emitted > 0;
}

static int tokenizer_load_source(tokenizer_token* token) {
	if (token == NULL || token->internal_fp == NULL) return 0;

	if (fseek(token->internal_fp, 0, SEEK_END) != 0) return 0;
	long file_size = ftell(token->internal_fp);
	if (file_size < 0) {
		fseek(token->internal_fp, 0, SEEK_SET);
		return 0;
	}
	if (fseek(token->internal_fp, 0, SEEK_SET) != 0) return 0;

	// Keep a source snapshot so diagnostics can print excerpts after token movement.
	token->internal_source = (char*)malloc((size_t)file_size + 1);
	if (token->internal_source == NULL) {
		fseek(token->internal_fp, 0, SEEK_SET);
		return 0;
	}

	size_t bytes_read = fread(token->internal_source, 1, (size_t)file_size, token->internal_fp);
	char* loaded_source = token->internal_source;
	loaded_source[bytes_read] = '\0';
	token->internal_source = loaded_source;
	token->internal_source_length = (long)bytes_read;

	if (fseek(token->internal_fp, 0, SEEK_SET) != 0) return 0;
	return 1;
}

static void tokenizer_recalculate_position(tokenizer_token* token, long pos) {
	if (token == NULL) return;

	token->internal_line = 1;
	token->internal_column = 1;

	if (pos > 0 && token->internal_source != NULL) {
		long limit = pos;
		if (limit > token->internal_source_length) {
			limit = token->internal_source_length;
		}

		for (long i = 0; i < limit; i++) {
			char chr = token->internal_source[i];
			if (chr == '\n') {
				token->internal_line++;
				token->internal_column = 1;
			}
			else {
				token->internal_column++;
			}
		}
	}

	token->line = token->internal_line;
	token->column = token->internal_column;
}

void add_text_with_expand_capacity(tokenizer_token* token, char chr) {
	if (token->internal_text_index < token->internal_text_size - 2) {
		token->text[token->internal_text_index++] = chr;
		token->text[token->internal_text_index] = '\0';
	}
}

void tokenizer_close(tokenizer_token* token) {
	if (token != NULL) {
		if (token->internal_fp) fclose(token->internal_fp);
		if (token->internal_source != NULL) free(token->internal_source);
		if (token->file_name != NULL) free(token->file_name);
		if (token->preprocessor_context != NULL) {
			preprocessor_context_destroy(token->preprocessor_context);
			token->preprocessor_context = NULL;
		}
		if (g_active_token == token) {
			g_active_token = NULL;
		}
		free(token);
	}
}

tokenizer_token* tokenizer_create() {
	// create a new tokenizer token
	tokenizer_token* token = (tokenizer_token*)malloc(sizeof(tokenizer_token));
	if (token == NULL) return NULL;
	// initialize the token
	token->token = START_OF_FILE;
	token->file_name = NULL;
	token->line = 1;
	token->column = 1;
	token->internal_fp = NULL;
	token->internal_source = NULL;
	token->internal_source_length = 0;
	token->internal_text_index = 0;
	token->internal_text_size = TOKENIZER_INLINE_TEXT_CAPACITY;
	token->internal_line = 1;
	token->internal_column = 1;
	token->diagnostics_emitted = 0;
	for (int i = 0; i < token->internal_text_size; i++) token->text[i] = '\0';
	// initialize the preprocessor context
	token->skip_preprocessor_check = 0;
	token->preprocessor_context = preprocessor_context_create();
	if (token->preprocessor_context == NULL) {
		free(token);
		return NULL;
	}
	tokenizer_set_active(token);
	return token;
}

tokenizer_token* tokenizer_open(const char* filename) {
	// open the file for scanning
	tokenizer_token* token = tokenizer_create();
	if (token == NULL) return NULL;
	token->internal_fp = fopen(filename, "r");

	if (token->internal_fp == NULL) {
		// failed, free the token and return NULL
		token->internal_fp = NULL;
		tokenizer_close(token);
		return NULL;
	}

	// keep the full path so diagnostics are easy to locate in the caller
	token->file_name = (char*)malloc(strlen(filename) + 1);
	if (token->file_name == NULL) {
		tokenizer_close(token);
		return NULL;
	}
	strcpy_s(token->file_name, strlen(filename) + 1, filename);
	tokenizer_load_source(token);
	tokenizer_set_active(token);

	// success
	return token;
}

long tokenizer_get_position(tokenizer_token* token) {
	// get the current position in the file
	if (token == NULL || token->internal_fp == NULL) return -1;
	tokenizer_set_active(token);
	long pos = ftell(token->internal_fp);
	if (pos < 0) return -1;
	return pos;
}

int tokenizer_set_position(tokenizer_token* token, long pos) {
	// set the current position in the file
	if (token == NULL || token->internal_fp == NULL) return -1;
	if (fseek(token->internal_fp, pos, SEEK_SET) != 0) return -1;
	tokenizer_recalculate_position(token, pos);
	tokenizer_set_active(token);
	return 0;
}

int read_until_next_character_extra(tokenizer_token* token) {
	if (token == NULL || token->internal_fp == NULL) return EOF;
	int chr = EOF;
	while (1) {
		// read next char
		chr = fgetc(token->internal_fp);
		if (chr == EOF) break;
		// track line and column
		if (chr == '\n') {
			token->internal_line++;
			token->internal_column = 1;
		} else {
			token->internal_column++;
		}
		// remove whitespace
		if (chr == ' ' || chr == '\t' || chr == '\n' || chr == '\r') continue;
		// handle line continuation (backslash followed by newline)
		if (chr == '\\') {
			int next = fgetc(token->internal_fp);
			if (next == '\n') {
				token->internal_line++;
				token->internal_column = 1;
				continue;
			}
			else if (next == '\r') {
				next = fgetc(token->internal_fp);
				if (next == '\n') {
					token->internal_line++;
					token->internal_column = 1;
				}
				else if (next != EOF) {
					ungetc(next, token->internal_fp);
					token->internal_line++;
					token->internal_column = 1;
				}
				continue;
			}
			else if (next != EOF) {
				ungetc(next, token->internal_fp);
			}
		}
		// Remove comments before token classification so parser code never sees them.
		if (chr == '/') {
			chr = fgetc(token->internal_fp);
			token->internal_column++;
			if (chr == '/') {
				// remove under a new line
				while (1) {
					// get the next character
					chr = fgetc(token->internal_fp);
					if (chr == EOF) break;
					if (chr == '\n') {
						token->internal_line++;
						token->internal_column = 1;
						break;
					}
					if (chr == '\r') break;
					token->internal_column++;
				}
				continue;
			}
			else if (chr == '*') {
				// remove until '*/'
				while (1) {
					// get the next character
					chr = fgetc(token->internal_fp);
					if (chr == EOF) break;
					if (chr == '\n') {
						token->internal_line++;
						token->internal_column = 1;
					} else {
						token->internal_column++;
					}
					if (chr == '*')
					{
						// check for end of comment
						chr = fgetc(token->internal_fp);
						if (chr == EOF) break;
						if (chr == '\n') {
							token->internal_line++;
							token->internal_column = 1;
						} else {
							token->internal_column++;
						}
						if (chr == '/') break;
						if (chr == '*') {
							// add it back
							ungetc(chr, token->internal_fp);
							token->internal_column--;
						}
					}
				}
				continue;
			}

			// put it back as this is division
			ungetc(chr, token->internal_fp);
			token->internal_column--;
			chr = '/';
		}

		// found next character
		break;
	}
	return chr;
}

int read_until_next_character(tokenizer_token* token) {
	return read_until_next_character_extra(token);
}

tokenizer_token* tokenizer_next(tokenizer_token* token) {
	// read the next token
	if (token == NULL || token->internal_text_size <= 0) {
		if (token != NULL) tokenizer_close(token);
		return NULL;
	}
	tokenizer_set_active(token);

	// initialize the token
	token->token = INVALID;
	token->text[0] = '\0';
	token->internal_text_index = 0;

	// get the next character and skip whitespace and comments
	int chr = read_until_next_character(token);

	// store the line and column where this token starts
	token->line = token->internal_line;
	token->column = token->internal_column - 1; // -1 because we already read one char

	// check if this is a file BOM (eg. UTF-8)
	// BOM bytes are in range 0x80-0xFF, which appear as values > 127
	while (chr != EOF && chr >= 128 && chr <= 255) {
		chr = read_until_next_character(token);
	}

	// check if at the end
	if (chr == EOF) {
		// end of file
		token->token = END_OF_FILE;
		return token;
	}

	// determine the token

	// check if identifier or string/char prefix (L, u, U, u8)
	if (isalpha(chr) || chr == '_')
	{
		token->token = IDENTIFIER;
		// read until a non-identifier character
		while (1) {
			add_text_with_expand_capacity(token, chr);
			// get the next character
			chr = fgetc(token->internal_fp);
			token->internal_column++;
			if (chr == EOF) break;
			if (!isalnum(chr) && chr != '_')
			{
				// check for string/char prefix (L, u, U, u8)
				// Prefixes are consumed; the literal payload remains normalized.
				if (chr == '"' || chr == '\'') {
					// check if this is a valid prefix
					if ((token->internal_text_index == 1 && 
						(token->text[0] == 'L' || token->text[0] == 'u' || token->text[0] == 'U')) ||
						(token->internal_text_index == 2 && 
						token->text[0] == 'u' && token->text[1] == '8')) {
						// this is a prefixed string/char literal
						// put back the quote and let the string/char handler process it
						ungetc(chr, token->internal_fp);
						token->internal_column--;
						// clear the text buffer - the prefix is consumed
						token->text[0] = '\0';
						token->internal_text_index = 0;
						// re-read the quote
						chr = fgetc(token->internal_fp);
						token->internal_column++;
						if (chr == '"') {
							goto handle_string;
						} else {
							goto handle_char;
						}
					}
				}
				// put the character back
				ungetc(chr, token->internal_fp);
				token->internal_column--;
				break;
			}
		}

		// check if keyword
		token->token = SwitchToKeyword(token);

		return token;
	}

	// check if number constant
	else if (isdigit(chr)) {
		// warning - negative signs are represented as OPERATOR and NUMBER_CONSTANT
		token->token = NUMBER_CONSTANT;
		// read until a non-digit
		while (1) {
			add_text_with_expand_capacity(token, chr);
			// get the next character
			chr = fgetc(token->internal_fp);
			token->internal_column++;
			if (chr == EOF) break;
			if (!isdigit(chr) && 
				chr != '.' && chr != 'f' && chr != 'F' && // real
				chr != 'X' && chr != 'A' && chr != 'B' && chr != 'C' && chr != 'D' && chr != 'E' && chr != 'F' &&
				chr != 'x' && chr != 'a' && chr != 'b' && chr != 'c' && chr != 'd' && chr != 'e' && chr != 'f' && // hex
				chr != 'p' && chr != 'P' && // hex float exponent
				chr != '\'' && // digit separator
				chr != 'u' && chr != 'U' && // unsigned
				chr != 'l' && chr != 'L' && // long
				chr != 'z' && chr != 'Z' // C23 size_t suffix
				)
			{
				// put the character back
				ungetc(chr, token->internal_fp);
				token->internal_column--;
				break;
			}
		}

		return token;
	}

	// check if asterisk
	else if (chr == '*') {
		// warning * can be an OPERATOR, ASSIGNMENT, or ASTERISK
		token->token = ASTERISK;
		add_text_with_expand_capacity(token, chr);
		// use fgetc to not skip whitespace - operators must be contiguous
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if (chr == '=') {
			add_text_with_expand_capacity(token, chr);
			token->token = ASSIGNMENT;
		}
		else if (chr != EOF) {
			// put the character back
			ungetc(chr, token->internal_fp);
			token->internal_column--;
		}
		return token;
	}

	// check if =
	else if (chr == '=') {
		// check if operator or assignment
		token->token = ASSIGNMENT;
		add_text_with_expand_capacity(token, chr);
		// use fgetc to not skip whitespace - operators must be contiguous
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if (chr == '=') {
			token->token = OPERATOR;
			add_text_with_expand_capacity(token, chr);
		}
		else if (chr != EOF) {
			// put the character back
			ungetc(chr, token->internal_fp);
			token->internal_column--;
		}
		return token;
	}

	// check if -
	else if (chr == '-') {
		token->token = OPERATOR;
		// check if operator or dereference
		add_text_with_expand_capacity(token, chr);
		// use fgetc to not skip whitespace - operators must be contiguous
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if (chr == '>') {
			token->token = DEREFERENCE;
			add_text_with_expand_capacity(token, chr);
		}
		else if (chr == '-') {
			// this is -- operator
			add_text_with_expand_capacity(token, chr);
		}
		else if (chr == '=') {
			add_text_with_expand_capacity(token, chr);
			token->token = ASSIGNMENT;
		}
		else if (chr != EOF) {
			// put the character back
			ungetc(chr, token->internal_fp);
			token->internal_column--;
		}
		return token;
	}

	// check if +
	else if (chr == '+') {
		token->token = OPERATOR;
		add_text_with_expand_capacity(token, chr);
		// use fgetc to not skip whitespace - operators must be contiguous
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if (chr == '+') {
			// this is ++ operator
			add_text_with_expand_capacity(token, chr);
		}
		else if (chr == '=') {
			add_text_with_expand_capacity(token, chr);
			token->token = ASSIGNMENT;
		}
		else if (chr != EOF) {
			// put the character back
			ungetc(chr, token->internal_fp);
			token->internal_column--;
		}
		return token;
	}

	// check if < or >
	else if (chr == '<' || chr == '>') {
		token->token = OPERATOR;
		int first_chr = chr;
		add_text_with_expand_capacity(token, chr);
		// use fgetc to not skip whitespace - operators must be contiguous
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if (chr == first_chr) {
			// << or >>
			add_text_with_expand_capacity(token, chr);
			chr = fgetc(token->internal_fp);
			token->internal_column++;
		}

		// may be <= or <<= or >= or >>=
		if (chr == '=') {
			add_text_with_expand_capacity(token, chr);
			// check if <= (operator) or <<= (assignment)
			if (token->internal_text_index == 2) {
				token->token = OPERATOR;
			}
			else {
				token->token = ASSIGNMENT;
			}
		}
		else if (chr != EOF) {
			// put the character back
			ungetc(chr, token->internal_fp);
			token->internal_column--;
		}
		return token;
	}

	// check if !
	else if (chr == '!') {
		// check if operator
		token->token = OPERATOR;
		add_text_with_expand_capacity(token, chr);
		// use fgetc to not skip whitespace - operators must be contiguous
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if (chr == '=') {
			add_text_with_expand_capacity(token, chr);
		}
		else if (chr != EOF) {
			// put the character back
			ungetc(chr, token->internal_fp);
			token->internal_column--;
		}
		return token;
	}

	// check if & or | or % or ^ or '/'
	else if (chr == '|' || chr == '&' || chr == '%' || chr == '^' || chr == '/') {
		token->token = OPERATOR;
		int first_chr = chr;
		add_text_with_expand_capacity(token, chr);
		// use fgetc to not skip whitespace - operators must be contiguous
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if ((chr == '&' && first_chr == '&') || (chr == '|' && first_chr == '|')) {
			// && or ||
			add_text_with_expand_capacity(token, chr);
		}
		else if (chr == '=') {
			add_text_with_expand_capacity(token, chr);
			token->token = ASSIGNMENT;
		}
		else if (chr != EOF) {
			// put the character back
			ungetc(chr, token->internal_fp);
			token->internal_column--;
		}
		return token;
	}

	// check for '
	else if (chr == '\'') {
handle_char:
		// character constant
		token->token = CHAR_CONSTANT;
		chr = fgetc(token->internal_fp);
		token->internal_column++;
		if (chr == '\\') {
			// escaped character
			// eg. '\xff' or '\n' or '\'' or '\u0041'
			int count = 0;
			do {
				add_text_with_expand_capacity(token, chr);
				chr = fgetc(token->internal_fp);
				token->internal_column++;
				if (chr == EOF) {
					token->token = INVALID;
					return token;
				}
				// count to ensure that '\'' is captured
				count++;
			} while (count <= 1 || chr != '\'');
		} 
		else {
			// single character or multi-character constant
			while (chr != '\'' && chr != EOF) {
				add_text_with_expand_capacity(token, chr);
				chr = fgetc(token->internal_fp);
				token->internal_column++;
			}
		}
		if (chr != '\'') {
			// invalid character constant
			token->token = INVALID;
		}
		return token;
	}

	// check for "
	else if (chr == '"') {
handle_string:
		// string constant
		token->token = STRING_CONSTANT;
		int prv_chr = '\0';
		while (1) {
			// get the next character
			chr = fgetc(token->internal_fp);
			token->internal_column++;
			if (chr == '\n') {
				token->internal_line++;
				token->internal_column = 1;
			}
			if (chr == EOF) break;
			if (prv_chr != '\\' && chr == '"') break;
			if ((chr == '\n' || chr == '\r') && prv_chr == '\\') {
				// this is a multiline string and the slash should be removed
				if (token->internal_text_index > 0) {
					token->internal_text_index--;
				}
			}
			add_text_with_expand_capacity(token, chr);
			// ensure to only take into account matching '\\'s
			if (chr == '\\' && prv_chr == '\\') chr = '\0';
			prv_chr = chr;
		}
		return token;
	}

	// check for #
	else if (chr == '#') {
		// read until end of line
		token->token = PRE_PROCESSOR;
		add_text_with_expand_capacity(token, chr);
		int initial_spaces = 1;
		while (1) {
			// get the next character
			chr = fgetc(token->internal_fp);
			if (chr == EOF) break;
			if (chr == '\n' || chr == '\r') break;
			if (initial_spaces == 1 && (chr == ' ' || chr == '\t')) continue;
			else initial_spaces = 0; // after the first non-space character, we are no longer in initial spaces
			add_text_with_expand_capacity(token, chr);

			// multi-line support
			if (chr == '\\') {
				// get the next character
				chr = fgetc(token->internal_fp);
				if (chr == EOF) break;
				if (chr == '\n' || chr == '\r') {
					// this is a multiline string and the slash should be removed
					if (token->internal_text_index > 0) {
						token->internal_text_index--;
					}
					add_text_with_expand_capacity(token, chr);

					if (chr == '\r') {
						// check for line feed (for windows)
						chr = fgetc(token->internal_fp);
						if (chr == EOF) break;
						if (chr == '\n') {
							add_text_with_expand_capacity(token, chr);
						}
						else {
							// put the character back
							ungetc(chr, token->internal_fp);
						}
					}
				}
				else {
					// not a continuation - put the character back
					ungetc(chr, token->internal_fp);
				}
			}
		}

		// avoid reentrancy (eg. preprocessor is calling tokenizer_next)
		if (token->skip_preprocessor_check == 1) {
			// skip the preprocessor check
			return token;
		}

		// filter tokens based on preprocessor directives
		preprocessor_outcome outcome = preprocessor_outcome_none;
		do {
			outcome = preprocessor_filter(token);
			switch (outcome) {
			case preprocessor_outcome_error:
				tokenizer_error(token, "preprocessor directive failed");
				return token;
			case preprocessor_outcome_return:
				// return the current token
				return token;
			case preprocessor_outcome_goto_next:
				// skip the current token and then return
				return tokenizer_next(token);
			case preprocessor_outcome_loop:
				// loop back and check the current token
				break;
			default:
				tokenizer_error(token, "unexpected preprocessor outcome");
				return token;
			}
		} while (outcome == preprocessor_outcome_loop);

		tokenizer_error(token, "unexpected preprocessor outcome %d", outcome);
		return NULL;
	}

	// other tokens
	else {
		switch (chr) {
		case '.':
			// check for ellipsis (...)
			token->token = DOTREFERENCE;
			add_text_with_expand_capacity(token, chr);
			chr = fgetc(token->internal_fp);
			token->internal_column++;
			if (chr == '.') {
				add_text_with_expand_capacity(token, chr);
				chr = fgetc(token->internal_fp);
				token->internal_column++;
				if (chr == '.') {
					add_text_with_expand_capacity(token, chr);
					token->token = ELLIPSIS;
				}
				else if (chr != EOF) {
					// put back - this is invalid but let parser handle it
					ungetc(chr, token->internal_fp);
					token->internal_column--;
				}
			}
			else if (chr != EOF) {
				ungetc(chr, token->internal_fp);
				token->internal_column--;
			}
			return token;
		case ':':
			token->token = COLON;
			break;
		case '(':
			token->token = LEFT_PARAM;
			break;
		case ')':
			token->token = RIGHT_PARAM;
			break;
		case '{':
			token->token = LEFT_CURLYBRACE;
			break;
		case '}':
			token->token = RIGHT_CURLYBRACE;
			break;
		case '[':
			token->token = LEFT_BRACKET;
			break;
		case ']':
			token->token = RIGHT_BRACKET;
			break;
		case ';':
			token->token = SEMICOLON;
			break;
		case ',':
			token->token = COMMA;
			break;
		case '~':
		case '?':
			token->token = OPERATOR;
			break;
		default:
			// unknown token
			break;
		}

		// add the character
		add_text_with_expand_capacity(token, chr);
	}

	return token;
}

tokens SwitchToKeyword(tokenizer_token* token) {
	if (token == NULL || token->internal_text_index <= 0) return INVALID;

	// Length buckets keep keyword checks simple and deterministic for self-compile.
	if (token->internal_text_index == 2) {
		if (token->text[0] == 'd' && token->text[1] == 'o') return KEYWORD_DO;
		if (token->text[0] == 'i' && token->text[1] == 'f') return KEYWORD_IF;
	}
	else if (token->internal_text_index == 3) {
		if (token->text[0] == 'f') {
			if (strcmp(token->text, "for") == 0) return KEYWORD_FOR;
		}
		else if (token->text[0] == 'i') {
			if (strcmp(token->text, "int") == 0) return KEYWORD_INT;
		}
	}
	else if (token->internal_text_index == 4) {
		if (token->text[0] == 'a') {
			if (strcmp(token->text, "auto") == 0) return KEYWORD_AUTO;
		}
		else if (token->text[0] == 'c') {
			if (strcmp(token->text, "case") == 0) return KEYWORD_CASE;
			if (strcmp(token->text, "char") == 0) return KEYWORD_CHAR;
		}
		else if (token->text[0] == 'e') {
			if (strcmp(token->text, "else") == 0) return KEYWORD_ELSE;
			if (strcmp(token->text, "enum") == 0) return KEYWORD_ENUM;
		}
		else if (token->text[0] == 'g') {
			if (strcmp(token->text, "goto") == 0) return KEYWORD_GOTO;
		}
		else if (token->text[0] == 'l') {
			if (strcmp(token->text, "long") == 0) return KEYWORD_LONG;
		}
		else if (token->text[0] == 'v') {
			if (strcmp(token->text, "void") == 0) return KEYWORD_VOID;
		}
	}
	else if (token->internal_text_index == 5) {
		if (token->text[0] == 'b') {
			if (strcmp(token->text, "break") == 0) return KEYWORD_BREAK;
		}
		else if (token->text[0] == 'c') {
			if (strcmp(token->text, "const") == 0) return KEYWORD_CONST;
		}
		else if (token->text[0] == 'f') {
			if (strcmp(token->text, "float") == 0) return KEYWORD_FLOAT;
		}
		else if (token->text[0] == 's') {
			if (strcmp(token->text, "short") == 0) return KEYWORD_SHORT;
		}
		else if (token->text[0] == 'u') {
			if (strcmp(token->text, "union") == 0) return KEYWORD_UNION;
		}
		else if (token->text[0] == 'w') {
			if (strcmp(token->text, "while") == 0) return KEYWORD_WHILE;
		}
	}
	else if (token->internal_text_index == 6) {
		if (token->text[0] == 'd') {
			if (strcmp(token->text, "double") == 0) return KEYWORD_DOUBLE;
		}
		else if (token->text[0] == 'e') {
			if (strcmp(token->text, "extern") == 0) return KEYWORD_EXTERN;
		}
		else if (token->text[0] == 'r') {
			if (strcmp(token->text, "return") == 0) return KEYWORD_RETURN;
		}
		else if (token->text[0] == 's') {
			if (strcmp(token->text, "signed") == 0) return KEYWORD_SIGNED;
			if (strcmp(token->text, "sizeof") == 0) return KEYWORD_SIZEOF;
			if (strcmp(token->text, "static") == 0) return KEYWORD_STATIC;
			if (strcmp(token->text, "struct") == 0) return KEYWORD_STRUCT;
			if (strcmp(token->text, "switch") == 0) return KEYWORD_SWITCH;
		}
	}
	else if (token->internal_text_index == 7) {
		if (token->text[0] == 'd') {
			if (strcmp(token->text, "default") == 0) return KEYWORD_DEFAULT;
		}
		else if (token->text[0] == 't') {
			if (strcmp(token->text, "typedef") == 0) return KEYWORD_TYPEDEF;
		}
	}
	else if (token->internal_text_index == 8) {
		if (token->text[0] == 'c') {
			if (strcmp(token->text, "continue") == 0) return KEYWORD_CONTINUE;
		}
		else if (token->text[0] == 'r') {
			if (strcmp(token->text, "register") == 0) return KEYWORD_REGISTER;
		}
		else if (token->text[0] == 'u') {
			if (strcmp(token->text, "unsigned") == 0) return KEYWORD_UNSIGNED;
		}
		else if (token->text[0] == 'v') {
			if (strcmp(token->text, "volatile") == 0) return KEYWORD_VOLATILE;
		}
	}

	// keep the same token
	return token->token;
}
