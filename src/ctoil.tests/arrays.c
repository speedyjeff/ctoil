#include <stdlib.h>

// emit_il:file validate

// Global arrays
int array_of_ints[6] = {1,2,3,4,5,6};
int array_of_array_of_ints[6][6] = {0};

typedef struct struct_with_arrays_struct {
	int array_of_ints2[6];
	int array_of_array_of_ints2[6][6];
} struct_with_arrays;

// Basic array declaration and access
// emit_il:pattern newarr int32
// emit_il:pattern stelem.i4
// emit_il:pattern ldelem.i4
int ArrayFunction() {
	int a[10];
	a[0] = 1;
	a[1] = 2;
	a[2] = 3;
	a[3] = 4;
	a[4] = 5;
	a[5] = 6;
	a[6] = 7;
	a[7] = 8;
	a[8] = 9;
	a[9] = 10;
	return a[7];
}

// Array initialization variations
// emit_il:expect-fallback
int* ArrayFunction2() {
	int a[] = { 0,1+10+5 };
	char b[] = { 'a','b','c','d','e','f','g','h','i','j' };
	void* c[] = { NULL, &a };
	struct_with_arrays d[2] = {0};
	return a;
}

// emit_il:expect-fallback
void ArrayFunction3() {
	int a[10] = {0};
	int b[10] = a;
	*b = a;
}

// 2D and 3D arrays
// emit_il:expect-fallback
int* Array2DFunction() {
	int a[2][3] = { {1,2,3},{4,5,6} };
	a[0][1] = 10;
	return a;
}

// emit_il:expect-fallback
int* Array2DFunction2() {
	int a[2][3] = { 1,2,3,4,5,6 };
	return a;
}

// emit_il:expect-fallback
int* Array2DFunction3() {
	int a[2][2][2];
	a[0][0][0] = 10;
	return a;
}

// Array loops
int ArrayFunction4() {
	int a[10];
	for (int i = 1; i < 10; i++) {
		a[i-1] = i;
	}
}

int ArrayFunction5() {
	int a[10];
	int b[10] = { 1,1,1,1,1,1,1,1,1,1 };
	for (int i = 0; i < 10; i++) {
		a[i] = b[i];
	}
}

// Array of function pointers
typedef int (*fptr)();

// emit_il:expect-fallback
int ArrayFunction6() {
	fptr f_array[2];
	f_array[0] = ArrayFunction4;
	f_array[1] = ArrayFunction5;

	f_array[0]();

	return 0;
}

// Array with sizeof in size
// emit_il:pattern ldc.i4 0x8
// emit_il:pattern mul
// emit_il:pattern newarr int32
int ArrayFunction7() {
	int a = 100;
	long long l;
	int b[10 * sizeof(l)] = { 0 };
}

// Array access after cast
// emit_il:pattern castclass
int ComplexCastFunction() {
	void* a = malloc(10);
	char* b = &((char*)a)[0];
	free(a);
	return 0;
}

// emit_il:expect-fallback
void ComplexIfArray1(void* data) {
	if (((int*)data)[9] == 0)
		return 0;
	return 1;
}

// ========== Array Decay and Pointer Conversion ==========

// Basic array decay
// emit_il:expect-fallback
void ArrayDecayBasicFunction() {
	int arr[10];
	int* ptr = arr;
	ptr[0] = 42;
}

// Array decay in assignment
// emit_il:expect-fallback
int ArrayDecayAssignmentFunction() {
	int arr[5] = {1, 2, 3, 4, 5};
	int* ptr = arr;
	return ptr[2];
}

// Array decay in function call
void TakesPointer(int* p) {
	p[0] = 100;
}

// emit_il:expect-fallback
void ArrayDecayFunctionCallFunction() {
	int arr[10];
	TakesPointer(arr);
}

// Array parameter decay
// emit_il:expect-fallback
int ArrayParamFunction1(int arr[]) {
	int* ptr = &arr;
	return *ptr++;
}

void ArrayParameterFunction(int arr[10]) {
	arr[0] = 5;
}

void ArrayParameterFunction2(int arr[]) {
	arr[0] = 10;
}

int UseArrayParameter() {
	int data[5];
	ArrayParameterFunction(data);
	ArrayParameterFunction2(data);
	return data[0];
}

// Multidimensional array parameters
// emit_il:expect-fallback
int ArrayParamFunction2(int arr[][2]) {
	int* ptr = &ptr;
	return *(ptr + 1) + 100;
}

// emit_il:expect-fallback
int ArrayParamFunction3(int arr[][2][2]) {
	int* ptr = &ptr;
	return *ptr + 1;
}

// emit_il:expect-fallback
void MultiDimParamFunction(int arr[][4], int rows) {
	arr[0][0] = 100;
}

void UseMultiDimParam() {
	int data[3][4];
	MultiDimParamFunction(data, 3);
}

// Pointer arithmetic on decayed array
// emit_il:expect-fallback
int PointerArithmeticDecayFunction() {
	int arr[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
	int* ptr = arr;
	int* ptr2 = ptr + 5;
	return *ptr2;
}

// Array decay in expressions
// emit_il:expect-fallback
int ArrayDecayExpressionFunction() {
	int arr[5] = {10, 20, 30, 40, 50};
	return *(arr + 2);
}

// emit_il:expect-fallback
int ArrayNameExpressionFunction() {
	int arr[5] = {10, 20, 30, 40, 50};
	int result = arr[0] + arr[1];
	int* ptr = arr + 2;
	return result + *ptr;
}

// Sizeof array vs decayed pointer
// emit_il:expect-fallback
int SizeofArrayVsPointerFunction() {
	int arr[10];
	int* ptr = arr;
	int arr_size = sizeof(arr);
	int ptr_size = sizeof(ptr);
	return arr_size / ptr_size;
}

// Array decay in struct
typedef struct {
	int data[10];
} Container;

// emit_il:expect-fallback
void StructArrayDecayFunction() {
	Container c;
	int* ptr = c.data;
	ptr[0] = 42;
}

// Decay in return
// emit_il:expect-fallback
int* ReturnDecayedArrayFunction() {
	static int arr[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
	return arr;
}

int UseReturnedDecayedArray() {
	int* ptr = ReturnDecayedArrayFunction();
	return ptr[5];
}

// Array decay in ternary operator
// emit_il:expect-fallback
int ArrayDecayTernaryFunction(int condition) {
	int arr1[5] = {1, 2, 3, 4, 5};
	int arr2[5] = {10, 20, 30, 40, 50};
	int* ptr = condition ? arr1 : arr2;
	return ptr[0];
}

// Pointer to first element
// emit_il:expect-fallback
void PointerToFirstElementFunction() {
	int arr[10];
	int* ptr1 = arr;
	int* ptr2 = &arr[0];
}

// Array decay with const
// emit_il:expect-fallback
void ConstArrayDecayFunction() {
	const int arr[5] = {1, 2, 3, 4, 5};
	const int* ptr = arr;
	int val = ptr[2];
}

// Array subscript on pointer
// emit_il:expect-fallback
int PointerSubscriptFunction() {
	int arr[10];
	int* ptr = arr;
	ptr[5] = 42;
	return arr[5];
}

// Array decay in initialization
// emit_il:expect-fallback
int InitWithDecayFunction() {
	int source[5] = {1, 2, 3, 4, 5};
	int* dest = source;
	return dest[0];
}

// String literal decay
// emit_il:pattern call char PALIL::safe_char_at(string, int32)
void StringLiteralDecayFunction() {
	const char* str = "Hello";
	char first = str[0];
}

// Explicit array-to-pointer conversion
// emit_il:expect-fallback
void ExplicitConversionFunction() {
	int arr[10];
	int* ptr = (int*)arr;
	ptr[0] = 100;
}

// Array decay with typedef
typedef int IntArray[10];

// emit_il:expect-fallback
void TypedefArrayDecayFunction() {
	IntArray arr;
	int* ptr = arr;
	ptr[0] = 42;
}

// Comparing decayed pointers
// emit_il:expect-fallback
int CompareDecayedPointersFunction() {
	int arr[10];
	int* ptr1 = arr;
	int* ptr2 = &arr[0];
	return ptr1 == ptr2 ? 1 : 0;
}

// Multidimensional array decay
// emit_il:expect-fallback
void MultiDimDecayFunction() {
	int arr[3][4];
	int (*ptr)[4] = arr;
	ptr[0][0] = 42;
}
	
// emit_il:expect-fallback
void MultiDimDecayFunction2() {
	int arr[2][3][4];
	int (*ptr)[3][4] = arr;
	ptr[0][0][0] = 100;
}

// Array of arrays decay
// emit_il:expect-fallback
void ArrayOfArraysDecay() {
	int arr[5][10];
	int (*first_row)[10] = &arr[0];
	(*first_row)[0] = 1;
}

// No decay when taking address of array
// emit_il:expect-fallback
void NoDecayAddressFunction() {
	int arr[5];
	int (*ptr)[5] = &arr;
	(*ptr)[0] = 10;
}
