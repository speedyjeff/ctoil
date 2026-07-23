#include <stdlib.h>

// Default this file to validating IL, even if a method later needs to fall back
// to an explicit "not representable in IL yet" body.
// emit_il:file validate

// This function opts in to IL validation.
// emit_il:validate
// emit_il:pattern ldc.i4 0x2A
// emit_il:pattern ret
int ILConstantFunction() {
	return 42;
}

// Markers apply to the next function definition.
// emit_il:validate
// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern add
// emit_il:pattern stloc sum
int ILAddFunction(int a, int b) {
	int sum = a + b;
	return sum;
}

// emit_il:validate
// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern sub
int ILSubtractFunction(int a, int b) {
	return a - b;
}

// emit_il:validate
// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern div
int ILDivideFunction(int a, int b) {
	return a / b;
}

// emit_il:validate
// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern clt
int ILLessThanFunction(int a, int b) {
	return a < b;
}

// This function is kept out of IL validation on purpose to show the
// per-function skip marker.
// emit_il:skip
int ILExplicitlySkippedFunction(int value) {
	int total = 0;
	for (int i = 0; i < value; i++) {
		total += i;
	}
	return total;
}

// Another explicit opt-in with ordered IL checks.
// emit_il:validate
// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern mul
// emit_il:pattern ldarg c
// emit_il:pattern add
int ILMultiplyThenAddFunction(int a, int b, int c) {
	int result = a * b;
	return result + c;
}

// Comma expressions now lower as sequencing: evaluate the left side for side
// effects, discard its value, and keep the right-hand result.
// emit_il:validate
// emit_il:pattern ldarg a
// emit_il:pattern pop
// emit_il:pattern ldarg b
int ILFallbackCommaFunction(int a, int b) {
	return (a, b);
}

// No explicit validate marker here: this inherits the file default and is validated.
// emit_il:pattern ldarg input
// emit_il:pattern ldc.i4 0x1
// emit_il:pattern sub
int ILDefaultSkippedFunction(int input) {
	return input - 1;
}
