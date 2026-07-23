#include <stdlib.h>
#include <string.h>

// emit_il:file validate

// Candidate IL gap cases mirrored from ctoil's own source. These are now the
// shapes we still expect to reject or fall back on honestly.

// String truncation via nul terminator is now emitted as Substring
void TerminateString(char* text) {
    if (text == NULL) {
        return;
    }
    size_t length = strlen(text);
    text[length] = '\0';
}

// emit_il:expect-fallback
void TrimLeadingWhitespace(char* message) {
    if (message == NULL) {
        return;
    }

    while (*message == ' ' || *message == '\t') {
        memmove(message, message + 1, strlen(message));
    }
}

// emit_il:pattern stelem.i2
int MutableStringIndexFunction(char* text) {
    if (text == NULL || text[0] == '\0') {
        return 0;
    }

    text[0] = 'X';
    return text[0];
}

typedef struct InlineTextTokenStruct {
    char* text;
    char text_inline[16];
} InlineTextToken;

// emit_il:expect-fallback
int InlineTextAliasFunction() {
    InlineTextToken token = { 0 };
    token.text = token.text_inline;
    token.text_inline[0] = 'o';
    token.text_inline[1] = 'k';
    token.text_inline[2] = '\0';

    if (token.text == token.text_inline) {
        return token.text[1];
    }

    return 0;
}
