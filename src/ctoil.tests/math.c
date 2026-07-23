#include <stdlib.h>

// emit_il:file validate

// emit_il:pattern add
float AddFunction(float a, float b) {
	return a+ b;
}

// emit_il:pattern ldc.i4 -2
// emit_il:pattern add
int AddFunction2(int a) {
	int b = -2;
	return a +b;
}

// emit_il:pattern sub
double SubFunction(double a, double b) {
	return a-b;
}

// emit_il:pattern mul
int MulFunction(int a, int b) {
	return a *   b;
}

// emit_il:pattern div
long long DivFunction(long long a, long long b) {
	return a / 
		b;
}

// emit_il:pattern rem
unsigned int ModFunction(unsigned int a, unsigned int b) {
	return a 
		% 
		b;
}

// emit_il:pattern mul
// emit_il:pattern add
// emit_il:pattern div
int OrderOfOperationsFunction() {
	int a=1;
	int b = 2;
	int c = 3;
	int d = 4;
	return (a+(b*c))/d;
}

// emit_il:pattern mul
// emit_il:pattern div
// emit_il:pattern add
int OrderOfOperationsFunction2() {
	int a = 1;
	int b = 2;
	int c = 3;
	int d = 4;
	return a * b + d / c;
}

// emit_il:pattern and
int BitwiseFunction(int a, int b) {
	return a & b;
}

// emit_il:pattern or
int BitwiseOrFunction(int a, int b) {
	return a | b;
}

// emit_il:pattern xor
int BitwiseXorFunction(int a, int b) {
	return a ^ b;
}	

// emit_il:pattern not
int BitwiseNotFunction(int a) {
	return ~a;
}	

// emit_il:pattern shl
int BitwiseLeftShiftFunction(int a, int b) {
	return a << b;
}	

// emit_il:pattern shr
int BitwiseRightShiftFunction(int a, int b) {
	return a >> b;
}

// emit_il:pattern brfalse logical_false_
int BitwiseAndFunction(int a, int b) {
	return a && b;
}

// emit_il:pattern brtrue logical_true_
int BitwiseOrOrFunction(int a, int b) {
	return a || b;
}

// emit_il:pattern ceq
int BitwiseNotNotFunction(int a) {
	return !!a;
}

// emit_il:pattern brfalse
int BitwiseTernaryFunction(int a, int b, int c) {
	return a ? b : c;
}
