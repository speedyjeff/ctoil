#include <stdlib.h>

// emit_il:file validate

// Basic VLA declaration (C99)
// emit_il:pattern ldarg n
// emit_il:pattern newarr int32
// emit_il:pattern stelem.i4
void VLABasicFunction(int n) {
	int arr[n];
	arr[0] = 1;
	arr[n-1] = 42;
}

// VLA with initialization loop
// emit_il:pattern ldarg size
// emit_il:pattern newarr int32
// emit_il:pattern for_start_
// emit_il:pattern stelem.i4
void VLAInitFunction(int size) {
	int arr[size];
	for (int i = 0; i < size; i++) {
		arr[i] = i * 2;
	}
}

// VLA as function parameter
// emit_il:pattern int32[] arr
// emit_il:pattern ldarg arr
// emit_il:pattern stelem.i4
void VLAParameterFunction(int n, int arr[n]) {
	for (int i = 0; i < n; i++) {
		arr[i] = i;
	}
}

// emit_il:pattern ldc.i4 0x5
// emit_il:pattern newarr int32
// emit_il:pattern call void Global::VLAParameterFunction(int32, int32[])
// emit_il:pattern ldelem.i4
int UseVLAParameterFunction() {
	int data[5];
	VLAParameterFunction(5, data);
	return data[2];
}

// VLA with computed size
// emit_il:pattern ldarg rows
// emit_il:pattern ldarg cols
// emit_il:pattern mul
// emit_il:pattern newarr int32
void VLAComputedSizeFunction(int rows, int cols) {
	int size = rows * cols;
	int arr[size];
	arr[0] = 100;
}

// Multi-dimensional VLA
// emit_il:expect-fallback
void VLA2DFunction(int rows, int cols) {
	int matrix[rows][cols];
	matrix[0][0] = 1;
	matrix[rows-1][cols-1] = 99;
}

// emit_il:expect-fallback
void VLA2DInitFunction(int rows, int cols) {
	int matrix[rows][cols];
	for (int i = 0; i < rows; i++) {
		for (int j = 0; j < cols; j++) {
			matrix[i][j] = i * cols + j;
		}
	}
}

// VLA 2D as parameter
// emit_il:expect-fallback
void VLA2DParameterFunction(int rows, int cols, int matrix[rows][cols]) {
	matrix[0][0] = 42;
}

// emit_il:expect-fallback
int UseVLA2DParameter() {
	int data[3][4];
	VLA2DParameterFunction(3, 4, data);
	return data[0][0];
}

// VLA with different types
// emit_il:pattern newarr char
// emit_il:pattern newarr float32
// emit_il:pattern newarr float64
// emit_il:pattern stelem.r8
void VLATypesFunction(int n) {
	char char_arr[n];
	float float_arr[n];
	double double_arr[n];
	long long_arr[n];
	
	char_arr[0] = 'a';
	float_arr[0] = 3.14f;
	double_arr[0] = 2.718;
	long_arr[0] = 123456L;
}

// VLA in nested scopes
// emit_il:pattern ldarg n
// emit_il:pattern newarr int32
// emit_il:pattern ldc.i4 0x2
// emit_il:pattern mul
// emit_il:pattern newarr int32
void VLANestedScopeFunction(int n) {
	int outer[n];
	outer[0] = 10;
	{
		int inner[n * 2];
		inner[0] = 20;
	}
}

// 3D VLA
// emit_il:expect-fallback
void VLA3DFunction(int x, int y, int z) {
	int cube[x][y][z];
	cube[0][0][0] = 1;
	cube[x-1][y-1][z-1] = 999;
}

// VLA with sizeof
// emit_il:pattern ldarg n
// emit_il:pattern newarr int32
// emit_il:pattern ldc.i4 0x8
int VLASizeofFunction(int n) {
	int arr[n];
	return sizeof(arr);
}

// VLA pointer
// emit_il:expect-fallback
void VLAPointerFunction(int n) {
	int arr[n];
	int* ptr = arr;
	ptr[0] = 42;
	ptr[n-1] = 100;
}

// Multiple VLAs
// emit_il:pattern ldarg n
// emit_il:pattern newarr int32
// emit_il:pattern ldarg m
// emit_il:pattern newarr int32
// emit_il:pattern add
void MultipleVLAFunction(int n, int m) {
	int arr1[n];
	int arr2[m];
	int arr3[n + m];
	
	arr1[0] = 1;
	arr2[0] = 2;
	arr3[0] = 3;
}

// VLA with expression size
// emit_il:pattern ldarg n
// emit_il:pattern ldc.i4 0x2
// emit_il:pattern mul
// emit_il:pattern ldc.i4 0x1
// emit_il:pattern add
// emit_il:pattern newarr int32
void VLAExpressionSizeFunction(int n) {
	int arr[n * 2 + 1];
	arr[0] = 100;
}

// Passing VLA to function
// emit_il:skip
void ProcessVLA(int n, int arr[n]) {
	for (int i = 0; i < n; i++) {
		arr[i] *= 2;
	}
}

// emit_il:skip
void UseProcessVLA() {
	int size = 10;
	int data[size];
	for (int i = 0; i < size; i++) {
		data[i] = i;
	}
	ProcessVLA(size, data);
}

// VLA return via parameter
// emit_il:pattern int32[] result
// emit_il:pattern ldarg result
// emit_il:pattern mul
// emit_il:pattern stelem.i4
void VLAReturnViaParam(int n, int result[n]) {
	for (int i = 0; i < n; i++) {
		result[i] = i * i;
	}
}

// VLA with struct
typedef struct {
	int value;
} Item;

// emit_il:pattern newarr class Item
// emit_il:pattern newobj instance void Item::.ctor()
// emit_il:pattern stfld int32 class Item::'value'
void VLAStructFunction(int n) {
	Item items[n];
	items[0].value = 42;
	items[n-1].value = 100;
}

// Non-constant array sizes (runtime determined)
// emit_il:pattern ldc.i4 0x5
// emit_il:pattern ldc.i4 0x3
// emit_il:pattern add
// emit_il:pattern newarr int32
void VLARuntimeSizeFunction() {
	int runtime_size = 5 + 3;
	int arr[runtime_size];
	arr[0] = 1;
}

// VLA in conditional
// emit_il:skip
void VLAConditionalFunction(int condition, int n) {
	if (condition) {
		int arr[n];
		arr[0] = 100;
	} else {
		int arr[n * 2];
		arr[0] = 200;
	}
}

// VLA in loop
// emit_il:pattern for_start_
// emit_il:pattern ldloc i
// emit_il:pattern newarr int32
// emit_il:pattern stelem.i4
void VLAInLoopFunction() {
	for (int i = 1; i <= 5; i++) {
		int arr[i];
		arr[0] = i;
	}
}
