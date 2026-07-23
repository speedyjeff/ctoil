#include "il_analyze_scan.h"
#include <string.h>

int IlStartsWith(const char* text, const char* prefix) {
	size_t text_length = 0;
	size_t prefix_length = 0;
	size_t i = 0;

	if (text == NULL || prefix == NULL) {
		return 0;
	}

	text_length = strlen(text);
	prefix_length = strlen(prefix);
	if (text_length < prefix_length) {
		return 0;
	}

	i = 0;
	for (; i < prefix_length; i++) {
		if (text[i] != prefix[i]) {
			return 0;
		}
	}

	return 1;
}
