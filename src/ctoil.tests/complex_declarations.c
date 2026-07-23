#include <stdlib.h>

// emit_il:file validate

// Array of function pointers
// emit_il:pattern ldc.i4 0x1
int Func1() { return 1; }
int Func2() { return 2; }
int Func3() { return 3; }
void VoidFunc1() {}
void VoidFunc2() {}

// Mixed volatile/const qualifiers
// emit_il:expect-fallback
void MixedQualifiersFunction() {
	const volatile int a = 10;
	volatile const int b = 20;
	const int* volatile ptr1;
	volatile int* const ptr2 = NULL;
	const volatile int* const ptr3 = &a;
}

// Pointer to const volatile
// emit_il:expect-fallback
void PointerToConstVolatileFunction() {
	const volatile int val = 100;
	const volatile int* ptr = &val;
}

// Array of pointers to const
// emit_il:expect-fallback
void ArrayOfPointersToConst() {
	const int a = 1, b = 2, c = 3;
	const int* arr[3] = {&a, &b, &c};
}

// Function returning pointer to function
int Helper() { return 42; }

// Array of structs with function pointers
typedef struct FuncStruct {
	int (*func)();
	int id;
} FuncStruct;

// emit_il:expect-fallback
void ArrayOfStructsWithFunctionPointers() {
	FuncStruct arr[3] = {
		{Func1, 1},
		{Func2, 2},
		{Func3, 3}
	};
}

// Typedef for complex declaration
typedef int (*FuncPtr)(int, int);

// Const pointer to const pointer to const int
void TripleConstPointer() {
	const int val = 10;
	const int* const * const ptr = NULL;
}

// Volatile pointer to volatile pointer
// emit_il:expect-fallback
void DoubleVolatilePointer() {
	volatile int val = 10;
	volatile int* volatile ptr = &val;
}

// Function taking function pointer as parameter
// emit_il:skip
int ApplyFunction(int (*func)(int), int value) {
	return func(value);
}

// emit_il:pattern ldarg x
// emit_il:pattern ldc.i4 0x2
// emit_il:pattern mul
int DoubleValue(int x) {
	return x * 2;
}

// emit_il:expect-fallback
void UseFunctionTakingFunctionPointer() {
	int result = ApplyFunction(DoubleValue, 21);
}

// Complex typedef chain
typedef int MyInt;
typedef MyInt* MyIntPtr;
typedef MyIntPtr* MyIntPtrPtr;
typedef MyIntPtrPtr MyIntPtrArray[10];

void ComplexTypedefChain() {
	MyIntPtrArray arr;
}

// emit_il:expect-fallback
void ArrayOfFunctionPointersDecl() {
	int (*fptr_arr[3])() = {Func1, Func2, Func3};
	int result = fptr_arr[1]();
}

// emit_il:expect-fallback
int (*FunctionReturningArrayPointer())[5] {
	static int arr[5] = {1, 2, 3, 4, 5};
	return &arr;
}

// emit_il:expect-fallback
void UseFunctionReturningArrayPointer() {
	int (*ptr)[5] = FunctionReturningArrayPointer();
	int val = (*ptr)[2];
}

// emit_il:expect-fallback
int* ReturnPointer() {
	static int value = 99;
	return &value;
}

// emit_il:expect-fallback
int* (*PointerToFunctionReturningPointer())() {
	return &ReturnPointer;
}

// emit_il:expect-fallback
int (*ReturnFunctionPointer())(void) {
	return &Helper;
}

// emit_il:expect-fallback
void UseReturnedFunctionPointer() {
	int (*fptr)() = ReturnFunctionPointer();
	int result = fptr();
}

// emit_il:expect-fallback
void PointerToArrayOfPointers() {
	int a = 1, b = 2, c = 3;
	int* arr[3] = {&a, &b, &c};
	int* (*ptr)[3] = &arr;
}

// emit_il:expect-fallback
void ConstPointerToArray() {
	int arr[5] = {1, 2, 3, 4, 5};
	int (* const ptr)[5] = &arr;
}

// emit_il:pattern ldc.i4.0
// emit_il:pattern conv.i
void PointerToVariadicFunction() {
	int (*printf_ptr)(const char*, ...) = NULL;
}

typedef FuncPtr (*FuncPtrPtr)();

void TypedefComplexDecl() {
	FuncPtrPtr ptr;
}

void SpiralRuleFunction() {
	int (*ptr)[5];
	int* arr[5];
	int (*fptr)(int);
	int (*arr_fptr[3])();
}

// emit_il:expect-fallback
void ArrayOfPointersToFunctions() {
	void (*arr[2])() = {VoidFunc1, VoidFunc2};
}

int (*ComplexFunctionPointer(int a, char* b))(float, double) {
	return NULL;
}

// emit_il:expect-fallback
void PointerToArrayOfFunctionPointers() {
	int (*fptr_arr[3])() = {Func1, Func2, Func3};
	int (**ptr_to_arr)[3] = &fptr_arr;
}

// emit_il:expect-fallback
void Multi2DArrayOfFunctionPointers() {
	int (*arr[2][3])() = {
		{Func1, Func2, Func3},
		{Func1, Func2, Func3}
	};
}

// emit_il:expect-fallback
int UnsupportedFunction2() {
	int (*fptr)() = UnsupportedFunction1;
	if ((*fptr)() == 1) {
		return 0;
	}
	return 1;
}

void Function() {}

// emit_il:expect-fallback
void fptrFunction() {
	void* variable = (void (*)(void))&Function;
	return;
}
