#include <stdlib.h>
#include <string.h>

// emit_il:file validate

// String literals
// emit_il:pattern ldstr "Hello, World!"
// emit_il:pattern stloc str
void StringLiteralFunction() {
	char* str = "Hello, World!";
	const char* str2 = "Test string";
}

// Adjacent string literal concatenation
// emit_il:pattern ldstr "Hello, "
// emit_il:pattern ldstr "World!"
// emit_il:pattern call string [mscorlib]System.String::Concat(string, string)
void StringConcatenationFunction() {
	char* str = "Hello, " "World!";
	char* str2 = "This " "is " "a " "test";
}

// emit_il:pattern call string [mscorlib]System.String::Concat(string, string)
void StringConcatenationFunction2() {
	char* str = "Line 1\n"
				"Line 2\n"
				"Line 3";
}

// Wide strings
// emit_il:pattern ldstr "Wide string"
void WideStringFunction() {
	wchar_t* wstr = L"Wide string";
	const wchar_t* wstr2 = L"Another wide string";
}

// Read-only char* scanning with pointer-style advancement
// emit_il:pattern call instance int32 [mscorlib]System.String::get_Length()
// emit_il:pattern call instance char [mscorlib]System.String::get_Chars(int32)
int StartsWith(const char* text, const char* prefix) {
	if (text == NULL || prefix == NULL) {
		return 0;
	}

	while (*text != '\0' && *text == ' ') {
		text++;
	}

	if (strcmp(text, prefix) == 0) {
		return 1;
	}

	return 0;
}

// emit_il:pattern call uint64 PALIL::strlen(char[])
int EmbeddedNullLengthFunction() {
	char text[] = { 'a', 'b', '\0', 'c', 'd', '\0' };
	return (int)strlen(text);
}

// Same-buffer char* slices can now use managed string length and substring semantics.
// emit_il:pattern call instance int32 [mscorlib]System.String::get_Length()
// emit_il:pattern add
int PointerSpanLengthFunction(const char* text) {
	if (text == NULL) {
		return 0;
	}

	const char* start = text;
	const char* end = text;
	while (*end != '\0' && *end != '\n' && *end != '\r') {
		end++;
	}

	return (int)(end - start);
}

// emit_il:pattern call instance int32 [mscorlib]System.String::get_Length()
// emit_il:pattern cgt
// emit_il:pattern call instance string [mscorlib]System.String::Substring(int32)
int PointerRangeLoopFunction(const char* text) {
	if (text == NULL) {
		return 0;
	}

	const char* start = text;
	const char* end = text;
	while (*end != '\0' && *end != ':') {
		end++;
	}

	int width = 0;
	for (const char* cursor = start; cursor < end; cursor++) {
		width++;
	}

	return width;
}

// emit_il:pattern call string PALIL::strrchr(string, char)
// emit_il:pattern call instance int32 [mscorlib]System.String::get_Length()
// emit_il:pattern call instance string [mscorlib]System.String::Substring(int32)
// emit_il:pattern call char PALIL::safe_char_at(string, int32)
int PathBaseNameStartsWithLetter(const char* file_name) {
	if (file_name == NULL) {
		return 0;
	}

	const char* last_backslash = strrchr(file_name, '\\');
	const char* last_slash = strrchr(file_name, '/');
	const char* last_separator = last_backslash;
	if (last_separator == NULL || (last_slash != NULL && last_slash > last_separator)) {
		last_separator = last_slash;
	}

	const char* base_name = last_separator != NULL ? last_separator + 1 : file_name;
	if (base_name == NULL || base_name[0] == '\0') {
		return 0;
	}

	return base_name[0];
}

// String array initialization
// emit_il:expect-fallback
void StringArrayFunction() {
	char str1[] = "Hello";
	char str2[] = {'H', 'e', 'l', 'l', 'o', '\0'};
	char str3[10] = "Hi";
}

// char array vs char pointer
// emit_il:expect-fallback
void CharArrayVsPointerFunction() {
	char arr[] = "Array";
	char* ptr = "Pointer";
	arr[0] = 'a';
}

// Comprehensive escape sequences
void EscapeSequencesFunction() {
	char* str1 = "Tab\there";
	char* str2 = "New\nLine";
	char* str3 = "Carriage\rReturn";
	char* str4 = "Backslash\\here";
	char* str5 = "Quote\"here";
	char* str6 = "Single\'quote";
	char* str7 = "Null\0terminator";
	char* str8 = "Bell\a";
	char* str9 = "Backspace\b";
	char* str10 = "Form\ffeed";
	char* str11 = "Vertical\vtab";
	char* str12 = "Question\?mark";
}

// Strings made entirely of escape sequences
void EscapeOnlyStringFunction() {
	char* str1 = "\n\n\n";
	char* str2 = "\t\t\t";
	char* str3 = "\\\\\\";
}

void EscapeOnlyStringFunction2() {
	const char* str1 = "\n\n\n";
	const char* str2 = "\t\t\t";
	const char* str3 = "\\\\\\";
}

// Hex escape sequences in strings
void HexEscapeStringFunction() {
	char* str1 = "\x41\x42\x43";
	char* str2 = "\x48\x65\x6C\x6C\x6F";
}

// Octal escape sequences in strings
void OctalEscapeStringFunction() {
	char* str1 = "\101\102\103";
	char* str2 = "\110\145\154\154\157";
}

// Empty string
// emit_il:expect-fallback
void EmptyStringFunction() {
	char* str = "";
	char arr[] = "";
}

// Multi-line string
void MultiLineStringFunction() {
	char* str = "This is a \
multi-line \
string";
}

// String with mixed content
void MixedStringFunction() {
	char* str = "Text\twith\ttabs\nand\nnewlines\0and null";
}

// Array of strings
// emit_il:pattern newarr string
// emit_il:pattern stelem.ref
void StringArrayFunction2() {
	char* arr[] = {
		"First",
		"Second",
		"Third"
	};
}

void StringArrayFunction3() {
	char arr[][10] = {
		"One",
		"Two",
		"Three"
	};
}

// String comparison patterns
// emit_il:pattern ceq
void StringPatternFunction() {
	char* str1 = "abc";
	char* str2 = "abc";
	if (str1 == str2) {
		return;
	}
}

// Special characters
void SpecialCharStringFunction() {
	char* str1 = "!@#$%^&*()";
	char* str2 = "{}[]<>?/|";
	char* str3 = "~`-_=+;:,";
}

// Numeric strings
void NumericStringFunction() {
	char* str1 = "123456";
	char* str2 = "3.14159";
	char* str3 = "-42";
}
