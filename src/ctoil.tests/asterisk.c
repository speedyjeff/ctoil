#include <stdlib.h>

// emit_il:file validate

// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern mul
int MultiplyFunction(double a, double b) {
	return (int)(a * b);
}

float MultiplyFunction2(float a, float b) {
	a *= b;
	return a;
}

// emit_il:expect-fallback
int ByReferenceFunction(int* a) {
	return *a;
}

int ByReferenceFunction2(int* a) {
	// increment by size of int
	a += 1;
	return 0;
}

// emit_il:expect-fallback
void ByReferenceFunction2half(int* a) {
	*a = 1;
}

// emit_il:expect-fallback
int* ReturnByReferenceFunction() {
	int a[2];
	int* b = &a;
	*a = 1;
	return b;
}

// emit_il:expect-fallback
void MultipleRefVariables() {
	int* a, ** b, *c;
	int d = 0;
	a = &c;
	b = &a;
	**b = 10;
}

// emit_il:expect-fallback
void MultipleAsterisk() {
	int a = 0;
	int* b = &a;
	int c = !*b;
	return 1;
}

// Pointer assignment and manipulation combined
// emit_il:expect-fallback
void AssignmentAsterisk() {
	short c = 1;
	short* a = &c;
	*a++ = 2;
	*++a = 3;
	return 1;
}

// Function pointer with complex signature
typedef int (*complex_fptr)(int*, char, double);

// emit_il:expect-fallback
int ComplexFunctionForPointer(int* a, char b, double c) {
	return *a + b + (int)c;
}

// emit_il:expect-fallback
int FunctionPointerFunction() {
	complex_fptr fptr = &ComplexFunctionForPointer;
	int val = 10;
	return fptr(&val, 'a', 3.14);
}

// Pointer arithmetic
// emit_il:expect-fallback
int PointerArithmeticFunction() {
	int arr[10] = {0,1,2,3,4,5,6,7,8,9};
	int* ptr = arr;
	ptr += 5;
	int val = *ptr;
	ptr -= 2;
	val += *ptr;
	return val;
}

// emit_il:expect-fallback
int PointerArithmeticFunction2() {
	int arr[10] = {0};
	int* ptr1 = &arr[2];
	int* ptr2 = &arr[7];
	int diff = ptr2 - ptr1;
	return diff;
}

// Multi-level pointer dereferencing
// emit_il:expect-fallback
int MultiLevelPointerFunction() {
	int a = 100;
	int* b = &a;
	int** c = &b;
	int*** d = &c;
	int**** e = &d;
	return ****e;
}

// emit_il:expect-fallback
int ArrayOfPointersFunction() {
	int a = 1, b = 2, c = 3;
	int* arr_of_ptrs[3] = {&a, &b, &c};
	return *arr_of_ptrs[1];
}

// const pointer vs pointer to const
// emit_il:expect-fallback
int ConstPointerFunction() {
	int a = 10;
	int b = 20;
	int* const ptr = &a;
	*ptr = 15;
	return *ptr;
}

// emit_il:expect-fallback
int PointerToConstFunction() {
	int a = 10;
	const int* ptr = &a;
	int val = *ptr;
	int b = 20;
	ptr = &b;
	return *ptr;
}

// emit_il:expect-fallback
int ConstPointerToConstFunction() {
	int a = 10;
	const int* const ptr = &a;
	return *ptr;
}

// void* conversions
// emit_il:expect-fallback
int VoidPointerFunction() {
	int a = 42;
	void* vptr = &a;
	int* iptr = (int*)vptr;
	return *iptr;
}

// emit_il:expect-fallback
int VoidPointerFunction2() {
	double d = 3.14;
	void* vptr = &d;
	double* dptr = (double*)vptr;
	return (int)*dptr;
}

// NULL pointer comparisons
int NullPointerComparisonFunction() {
	int* ptr = NULL;
	if (ptr == NULL) return 1;
	return 0;
}

// emit_il:expect-fallback
int NullPointerComparisonFunction2() {
	int a = 10;
	int* ptr = &a;
	if (ptr != NULL) return 1;
	return 0;
}

int NullPointerComparisonFunction3() {
	int* ptr1 = NULL;
	int* ptr2 = NULL;
	if (ptr1 == ptr2) return 1;
	return 0;
}

// Pointer comparison
// emit_il:expect-fallback
int PointerComparisonFunction() {
	int arr[10] = {0};
	int* ptr1 = &arr[3];
	int* ptr2 = &arr[7];
	if (ptr1 < ptr2) return 1;
	return 0;
}

// Function returning pointer
// emit_il:expect-fallback
int* ReturnPointerFunction() {
	static int a = 100;
	return &a;
}

// emit_il:expect-fallback
int UseReturnedPointerFunction() {
	int* ptr = ReturnPointerFunction();
	return *ptr;
}

// Array of function pointers
int FuncA() { return 10; }
int FuncB() { return 20; }
int FuncC() { return 30; }

// emit_il:expect-fallback
int PointerToArrayFunction() {
	int arr[5] = {1,2,3,4,5};
	int (*ptr_to_array)[5] = &arr;
	return (*ptr_to_array)[2];
}

// emit_il:expect-fallback
int ArrayOfFunctionPointersFunction() {
	int (*fptr_arr[3])() = {FuncA, FuncB, FuncC};
	return fptr_arr[1]();
}

// emit_il:expect-fallback
int PointerIncrementFunction() {
	int arr[5] = {1,2,3,4,5};
	int* ptr = arr;
	int sum = 0;
	sum += *ptr++;
	sum += *ptr++;
	sum += *++ptr;
	return sum;
}

// emit_il:expect-fallback
int PointerDecrementFunction() {
	int arr[5] = {1,2,3,4,5};
	int* ptr = &arr[4];
	int sum = 0;
	sum += *ptr--;
	sum += *ptr--;
	sum += *--ptr;
	return sum;
}

// Pointer subscript notation
// emit_il:expect-fallback
int PointerSubscriptFunction() {
	int arr[5] = {1,2,3,4,5};
	int* ptr = arr;
	return ptr[2];
}
