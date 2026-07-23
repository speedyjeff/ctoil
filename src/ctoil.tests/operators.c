#include <stdlib.h>

// emit_il:file validate

// emit_il:pattern ldarg a
int OperatorFunction(int a) {
	// intentional spacing
	return + // in the middle of the operator
		+ a;
}

// emit_il:pattern sub
int OperatorFunction2(int a) {
	// intentional spacing
	return -- a;
}

// emit_il:pattern dup
// emit_il:pattern starg a
int OperatorFunction3(int a) {
	return a++;
}

// emit_il:pattern dup
// emit_il:pattern starg a
int OperatorFunction4(int a) {
	return a--;
}

// emit_il:pattern neg
int OperatorFunction5(int a) {
	return -a;
}

// emit_il:pattern ldarg a
int OperatorFunction6(int a) {
	return +a;
}

// emit_il:pattern add
int AssignmentFunction(int a, int b) {
	// intentional spacing
	a+=b;
	return a;
}

// emit_il:pattern sub
int AssignmentFunction2(int a, int b) {
	a -= b;
	return a;
}

// emit_il:pattern mul
int AssignmentFunction3(int a, int b) {
	a *= b;
	return a;
}

// emit_il:pattern div
int AssignmentFunction4(int a, int b) {
	a /=   b;
	return a;
}

// emit_il:pattern rem
int AssignmentFunction5(int a, int b) {
	a %=b;
	return a;
}

// emit_il:pattern and
int AssignmentFunction6(int a, int b) {
	a&=b;
	return a;
}

// emit_il:pattern or
int AssignmentFunction7(int a, int b) {
	a |= b;
	return a;
}

// emit_il:pattern xor
int AssignmentFunction8(int a, int b) {
	a ^= b;
	return a;
}

// emit_il:pattern shl
int AssignmentFunction9(int a, int b) {
	a <<= b;
	return a;
}

// emit_il:pattern shr
int AssignmentFunction10(int a, int b) {
	a >>= b;
	return a;
}

// emit_il:pattern starg a
int AssignmentFunction11(int a, int b) {
	a = b;
	return a;
}

// emit_il:pattern stloc b
int AssignmentFunction12(int a) {
	int b = a;
	return b;
}

// emit_il:expect-fallback
int PtrAssignmentFunction(int* a, int b) {
	*a += b;
	return *a;
}


typedef struct AssignmentStruct {
	int a;
	int b;
} AssignmentStruct;

// emit_il:pattern stfld int32 class AssignmentStruct::a
int AssignmentFunction13(AssignmentStruct* a, AssignmentStruct b) {
	a->a += b.a;
	b.b += a->b;
	if (a->a == b.b && a->b == b.a) {
		return 1;
	}
	return b.b + b.a + a->a + a->b;
}

// emit_il:pattern ceq
int EqualFunction(int a, int b) {
	return a == b;
}
// emit_il:pattern ceq
int NotEqualFunction(int a, int b) {
	return a != b;
}

// emit_il:pattern clt
int LessThanFunction(int a, int b) {
	return a < b;
}

// emit_il:pattern cgt
int GreaterThanFunction(int a, int b) {
	return a > b;
}

// emit_il:pattern cgt
// emit_il:pattern ceq
int LessThanOrEqualFunction(int a, int b) {
	return a <= b;
}

// emit_il:pattern clt
// emit_il:pattern ceq
int GreaterThanOrEqualFunction(int a, int b) {
	return a >= b;
}

// emit_il:pattern shl
int ShiftFunction(int a, int b) {
	return a << b;
}

// emit_il:pattern shr
int ShiftFunction2(int a, int b) {
	return a >> b;
}

// emit_il:pattern add
// emit_il:pattern sub
int OperatorFunction7() {
	int a = 0;
	a++;
	++a;
	--a;
	a--;
	return a;
}

// emit_il:expect-fallback
int OperatorFunction8() {
	int a = 0;
	int* ptr = &a;
	(*ptr)++;
	return a;
}

// emit_il:expect-fallback
int OperatorFunction9() {
	int a = 0;
	int* ptr, ** pptr;
	a = ~(3);
	a = !(1);
	a = !!(1);
	int* b = NULL;
	b = &(a);
	ptr = &a;
	pptr = &ptr;
	a = **(pptr);
	return a;
}

// emit_il:pattern and
int OperatorFunction10() {
	int a = 1;
	int b = 0;
	int c = a & !b;
	return c;
}

// emit_il:expect-fallback
int OperatorFunction11() {
	int a = 1;
	int* b = &a;
	int i = sizeof(void*) * *b;
	return i;
}
