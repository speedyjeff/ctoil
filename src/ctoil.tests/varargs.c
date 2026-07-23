#include <stdlib.h>
#include <stdarg.h>

// emit_il:file validate

// Simple variadic function
// emit_il:pattern newobj instance void CToilVarArgs::.ctor()
// emit_il:pattern ldelem.ref
// emit_il:pattern unbox.any int32
int SumVariadic(int count, ...) {
	va_list args;
	va_start(args, count);
	int sum = 0;
	for (int i = 0; i < count; i++) {
		sum += va_arg(args, int);
	}
	va_end(args);
	return sum;
}

// emit_il:pattern newarr object
// emit_il:pattern box int32
// emit_il:pattern call int32 Global::SumVariadic(int32, object[])
int CallSumVariadic() {
	return SumVariadic(3, 10, 20, 30);
}

// Variadic with different types
// emit_il:pattern newobj instance void CToilVarArgs::.ctor()
void PrintVariadic(const char* format, ...) {
	va_list args;
	va_start(args, format);
	va_end(args);
}

// emit_il:pattern newarr object
// emit_il:pattern call void Global::PrintVariadic(string, object[])
void CallPrintVariadic() {
	PrintVariadic("%d %s %f", 42, "hello", 3.14);
}

// Variadic with mixed types
// emit_il:pattern newobj instance void CToilVarArgs::.ctor()
// emit_il:pattern unbox.any float64
// emit_il:pattern div
double AverageVariadic(int count, ...) {
	va_list args;
	va_start(args, count);
	double sum = 0.0;
	for (int i = 0; i < count; i++) {
		sum += va_arg(args, double);
	}
	va_end(args);
	return sum / count;
}

// emit_il:pattern newarr object
// emit_il:pattern box float64
// emit_il:pattern call float64 Global::AverageVariadic(int32, object[])
double CallAverageVariadic() {
	return AverageVariadic(4, 1.0, 2.5, 3.7, 4.2);
}

// Variadic with pointer arguments
// emit_il:expect-fallback
int* FindMaxVariadic(int count, ...) {
	va_list args;
	va_start(args, count);
	int* max = va_arg(args, int*);
	for (int i = 1; i < count; i++) {
		int* current = va_arg(args, int*);
		if (*current > *max) {
			max = current;
		}
	}
	va_end(args);
	return max;
}

// emit_il:expect-fallback
int CallFindMaxVariadic() {
	int a = 10, b = 20, c = 15;
	int* result = FindMaxVariadic(3, &a, &b, &c);
	return *result;
}

// Variadic returning pointer
// emit_il:pattern call string PALIL::char_buffer_to_string(char[])
char* ConcatVariadic(int count, ...) {
	va_list args;
	va_start(args, count);
	static char buffer[1024];
	buffer[0] = '\0';
	va_end(args);
	return buffer;
}

// Variadic with single argument
// emit_il:pattern ldelem.ref
// emit_il:pattern unbox.any int32
int SingleArgVariadic(int first, ...) {
	va_list args;
	va_start(args, first);
	int second = va_arg(args, int);
	va_end(args);
	return first + second;
}

// emit_il:pattern newarr object
// emit_il:pattern call int32 Global::SingleArgVariadic(int32, object[])
int CallSingleArgVariadic() {
	return SingleArgVariadic(5, 10);
}

// Nested va_list usage
// emit_il:pattern ldfld object[] class CToilVarArgs::values
// emit_il:pattern unbox.any int32
int NestedVariadicHelper(va_list args) {
	int val = va_arg(args, int);
	return val * 2;
}

// emit_il:pattern newobj instance void CToilVarArgs::.ctor()
// emit_il:pattern call int32 Global::NestedVariadicHelper(class CToilVarArgs)
int NestedVariadic(int count, ...) {
	va_list args;
	va_start(args, count);
	int result = NestedVariadicHelper(args);
	va_end(args);
	return result;
}

// emit_il:pattern newarr object
// emit_il:pattern call int32 Global::NestedVariadic(int32, object[])
int CallNestedVariadic() {
	return NestedVariadic(1, 21);
}
