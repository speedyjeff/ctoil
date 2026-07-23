#include <stdlib.h>
#include <stdio.h>

// emit_il:file validate

// Comma in declarations
void CommaDeclarationFunction() {
	int a = 1, b = 2, c = 3;
	int *p = NULL, **pp = NULL;
	int x, y = 10, z;
}

// emit_il:skip
void CommaDeclarationFunction2() {
	int a = 0, *b = &a, c = *b;
}

// Comma in for loops
void CommaForLoopFunction() {
	for (int i = 0, j = 10; i < j; i++, j--) {
		continue;
	}
}

void CommaForLoopFunction2() {
	int sum = 0;
	for (int i = 0, j = 0, k = 0; i < 10; i++, j += 2, k += 3) {
		sum += i + j + k;
	}
}

// Comma in function arguments (not comma operator)
int MultiArgFunction(int a, int b, int c) {
	return a + b + c;
}

// emit_il:pattern call int32 Global::MultiArgFunction(int32, int32, int32)
int CallMultiArgFunction() {
	return MultiArgFunction(1, 2, 3);
}

// emit_il:pattern ldc.i4 0x5
// emit_il:pattern stloc a
// emit_il:pattern ldc.i4 0xA
// emit_il:pattern stloc b
// emit_il:pattern ldloc a
// emit_il:pattern ldloc b
// emit_il:pattern add
int CommaExpressionFunction() {
	int a = 0, b = 0;
	int result = (a = 5, b = 10, a + b);
	return result;
}

// emit_il:pattern ldloc x
// emit_il:pattern ldc.i4 0x2
// emit_il:pattern add
// emit_il:pattern stloc x
// emit_il:pattern ldloc x
// emit_il:pattern ldc.i4 0x3
// emit_il:pattern mul
int CommaExpressionFunction2() {
	int x = 1;
	int y = (x += 2, x * 3);
	return y;
}

// emit_il:skip
void CommaForLoopFunction3() {
	for (int i = 0, *p = &i; i < 5; i++, (*p)++) {
		continue;
	}
}

// emit_il:pattern ldloc a
// emit_il:pattern ldc.i4.1
// emit_il:pattern add
// emit_il:pattern stloc a
// emit_il:pattern ldloc a
// emit_il:pattern ldc.i4 0x1
// emit_il:pattern add
int CommaPrecedenceFunction() {
	int a = 5;
	int b = (a++, a + 1);
	return b;
}

int CommaPrecedenceFunction2() {
	int x = 1, y = 2;
	int z = x + (y++, y * 2);
	return z;
}

// emit_il:pattern mul
// emit_il:pattern stloc a
int CommaSideEffectsFunction() {
	int a = 10;
	int b = (a = a + 5, a *= 2);
	return b;
}

// emit_il:pattern add
// emit_il:pattern stloc x
int CommaSideEffectsFunction2() {
	int x = 1;
	int y = (++x, ++x, ++x);
	return y;
}

// emit_il:pattern brfalse if_false_
// emit_il:pattern mul
int CommaConditionalFunction() {
	int a = 5;
	int b = (a > 0) ? (a++, a * 2) : (a--, a / 2);
	return b;
}

int NestedCommaFunction() {
	int a = 1;
	int b = (a++, (a++, a + 1));
	return b;
}

int NestedCommaFunction2() {
	int x = 0, y = 0;
	int z = (x = 5, (y = x + 1, x + y));
	return z;
}

// emit_il:skip
int CommaPointerFunction() {
	int arr[5] = {1, 2, 3, 4, 5};
	int* p = arr;
	int val = (*p++, *p++, *p);
	return val;
}

// emit_il:pattern add
// emit_il:pattern stloc a
int CommaReturnFunction() {
	int a = 10;
	return (a++, a * 2);
}

// emit_il:pattern mul
int CommaReturnFunction2() {
	int x = 5, y = 10;
	return (x += y, y *= 2, x + y);
}

int HelperFunc(int x) {
	return x * 2;
}

// emit_il:pattern call int32 Global::HelperFunc(int32)
// emit_il:pattern add
int CommaFunctionCallFunction() {
	int a = 5;
	int result = (a = HelperFunc(a), a + 10);
	return result;
}

// emit_il:pattern add
int MultipleCommaFunction() {
	int a = 1, b = 2, c = 3;
	int result = (a++, b++, c++, a + b + c);
	return result;
}

int CommaArrayIndexFunction() {
	int arr[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
	int i = 0;
	int val = arr[(i++, i++, i)];
	return val;
}

int CommaAssignmentFunction() {
	int a, b, c;
	a = (b = 5, c = 10, b + c);
	return a;
}

void CommaWhileFunction() {
	int i = 0, j = 10;
	while ((i++, j--, i < 5)) {
		continue;
	}
}

int CommaCastFunction() {
	int a = 5;
	float f = (float)(a++, a * 2);
	return (int)f;
}

// emit_il:skip
int UnsupportedFunction5() {
	int a = 0;
	while (a < 10) a++, a++;
	return 0;
}

#define MACRO_WITH_PARAMS(a, b) \
	{ \
		int _a = (a); \
		int _b = (b); \
		printf("%d, %d\n", _a, _b); \
	}

// emit_il:skip
void FunkyParameterListFunction() {
	MACRO_WITH_PARAMS(0, (1, 2));
}
