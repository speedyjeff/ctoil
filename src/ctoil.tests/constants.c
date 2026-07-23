#include <stdlib.h>

// emit_il:file validate

// emit_il:pattern ldc.i4 0x2A
// emit_il:pattern ldc.i4 0x41
void CharacterFunction() {
	char c = '*';
	char n = '\0';
	char s = '\\';
	char c2 = '\x41'; // hex
	char c3 = '\xff'; // hex 
	char c4 = '\xAB'; // hex
	char c5 = '\u0041'; // unicode
	char c6 = '\U00000041'; // unicode
	char c7 = '\n'; // newline
	char c8 = '\r'; // carriage return
	char c9 = '\t'; // tab
	char c10 = '\v'; // vertical tab
	char c11 = '\f'; // form feed
	char c12 = '\a'; // alert (bell)
	char c13 = '\b'; // backspace
	char c14 = '\?'; // question mark
	char c15 = '\''; // single quote
	char c16 = '\"'; // double quote
	char c17 = '\\'; // backslash
	char c18 = '\x1B'; // escape character
	char c19 = '\u00A9'; // copyright symbol
	char c20 = '\U0001F600'; // grinning face emoji
}

// emit_il:pattern ldstr "Hello, world!"
void StringFunction() {
	char* s = "Hello, world!";
}

// emit_il:pattern ldstr "the first line continued on the next line and the last line"
void StringFunction2() {
	char* s = "the first line \
continued on the next line \
and the last line";
}

// emit_il:pattern ldc.i4 0xA2
// emit_il:pattern ldc.i4 0xABCD10
// emit_il:pattern ldc.i4 0xE
// emit_il:pattern ldc.i4 0xFE
// emit_il:pattern ldc.i4 0xF4240
// emit_il:pattern ldc.i8 0x1E157
void IntFunction() {
	// hex
	int i = 0xA2;
	int i2 = 0X1F;
	int i3 = 0xAb'CD10;
	// octal
	int o = 016;
	// binary
	int b = 0b10;
	int b2 = 0B1110;
	int b3 = 0b1111'1110;
	// negative
	int n = -1;

	int n2 = 1'000'000;

	long long ll = 102034LL;
	long long ll2 = 102034ll;
	unsigned long long ull = 123223ULL;
	unsigned long long ull2 = 123223ull;
}

// emit_il:pattern ldc.r4 1.0
// emit_il:pattern ldc.r8 1.0
void RealFunction() {
	// float
	float f = 1.0f;
	float f2 = 1.0F;
	// double
	double d = 1.0;
}
