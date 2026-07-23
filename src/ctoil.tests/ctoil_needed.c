#include <stdlib.h>
#include <stdarg.h>

// emit_il:file validate

// These cases mirror patterns used inside src\ctoil and are needed to support
// running ctoil end-to-end on the IL backend.

typedef struct CtoilListLikeStruct {
	int length;
	int capacity;
	void** values;
} CtoilListLike;

// Needed to support ctoil: list.c stores generic items in a void** buffer.
// emit_il:pattern newarr object
// emit_il:pattern stelem.ref
// emit_il:pattern ldelem.ref
// emit_il:pattern castclass [mscorlib]System.String
int CtoilListStorageFunction() {
	const char* value = "alpha";
	int length = 0;
	int capacity = 2;
	void** values = (void**)malloc(sizeof(void*) * capacity);
	if (values == NULL) {
		return -1;
	}

	values[length++] = value;

	char* stored = (char*)values[0];
	int result = stored[0];
	free(values);
	return result;
}

// Needed to support ctoil: list.c grows its storage with realloc().
// emit_il:pattern newarr object
// emit_il:pattern call void [mscorlib]System.Array::Copy(class [mscorlib]System.Array, class [mscorlib]System.Array, int32)
// emit_il:pattern stelem.ref
// emit_il:pattern castclass [mscorlib]System.String
int CtoilListReallocFunction() {
	const char* first = "first";
	const char* second = "second";
	void** values = (void**)malloc(sizeof(void*) * 1);
	if (values == NULL) {
		return -1;
	}

	values[0] = first;

	void** resized = (void**)realloc(values, sizeof(void*) * 2);
	if (resized == NULL) {
		free(values);
		return -1;
	}

	values = resized;
	values[1] = second;

	char* kept = (char*)values[0];
	char* grown = (char*)values[1];
	int kept_first = kept[0];
	int grown_first = grown[0];
	int result = kept_first + grown_first;
	free(values);
	return result;
}

// Needed to support ctoil: tokenizer.c indexes text buffers one byte at a time.
// emit_il:pattern ldelem.u2
int CtoilTokenizerBufferIndexFunction(char* text) {
	int count = 0;
	for (int i = 0; text[i] != '\0'; i++) {
		if (text[i] == 'a') {
			count++;
		}
	}
	return count;
}

// Needed to support ctoil: tokenizer.c grows and rewrites text buffers by index.
// emit_il:pattern newarr char
// emit_il:pattern ldelem.u2
int CtoilTextGrowthFunction(const char* text) {
	char copy[8];
	char first = text[0];
	copy[0] = first;
	copy[1] = '\0';
	int result = copy[0];
	return result;
}

// Needed to support ctoil: tokenizer_vdiagnostic() and emit_il_printf() are variadic wrappers.
// emit_il:pattern newobj instance void CToilVarArgs::.ctor()
// emit_il:pattern ldfld object[] class CToilVarArgs::values
// emit_il:pattern unbox.any int32
int CtoilDiagnosticWrapperFunction(const char* format, ...) {
	va_list args;
	va_start(args, format);
	int value = va_arg(args, int);
	va_end(args);
	return value;
}

// Needed to support ctoil: call sites must also pack trailing arguments into object[].
// emit_il:pattern newarr object
// emit_il:pattern box int32
// emit_il:pattern call int32 Global::CtoilDiagnosticWrapperFunction(string, object[])
int CallCtoilDiagnosticWrapperFunction() {
	return CtoilDiagnosticWrapperFunction("%d", 7);
}
