#include <stdlib.h>

// emit_il:file validate

typedef void *function_pointer(int, unsigned int);
typedef int* *function_pointer2(int a, int b);
typedef const volatile unsigned long long (*function_pointer4)(const unsigned int a, char* b);
typedef struct first_struct (*function_pointer5)(function_pointer2);
typedef int (*function_pointer6)(void *function_pointers6_inner(int a, float b, unsigned long long g), int b, float c, unsigned int (*function_pointers6_inner2)(void));
typedef void (*function_pointers7)();

void my_function_def(unsigned int a);

// emit_il:pattern .field public int32  a
// emit_il:pattern .field public float32[]  c
// emit_il:pattern .field public native int  ptr
typedef volatile struct first_struct {
	int a;
	float b, c[2];
	volatile const unsigned long long g;
	short d[10];
	int* ptr;
	int** pptr;
	void* vptr;
} first;

// emit_il:pattern .field public int32  a
// emit_il:pattern .field public float32  b
struct second_struct { int a; float b; };

typedef volatile enum first_enum {
	FIRST_ONE,
	FIRST_TWO,
	FIRST_THREE,
} first_enum;

enum second_enum {
	SECOND_ONE = 1,
	SECOND_TWO = 0b10,
	SECOND_THREE = 0x3,
	SECOND_FOUR = 04
};

typedef struct third_struct {
	// non-named inner types elevate the members directly to the outer struct
	volatile struct third_inner_struct {
		int b;
		struct third_inner_inner_struct {
			int c;
		} third_inner_inner;
	};
	int a;
	// this is seen as externally visible
	enum third_inner_enum {
		THIRD_INNER_ONE,
		THIRD_INNER_TWO,
		THIRD_INNER_THREE
	}third_enum, third_enum2;
	unsigned int d;
} third;

// emit_il:expect-fallback
// emit_il:pattern fourth_inner_union fourth_union not supported
typedef struct fourth_struct {
	union fourth_inner_union {
		int a;
		float b;
		double d;
	} fourth_union;
	float c;
} fourth;

typedef struct fifth_struct {
	unsigned int a;
	long long b;
	const int d;
	unsigned e;
	volatile f;
	volatile const unsigned long long g;
} fifth;


union first_union {
	int a;
	float b;
	double d;
} funion;

typedef union second_union {
	int a;
	float b;
	double d;
} sunion;

typedef volatile union third_union {
	int a;
} tunion;

typedef struct linked_list_struct {
	int value;
	struct linked_list_struct* next;
}linked_list;

struct second_extended_struct {
	struct second_struct extended;
};

struct third_extended_struct {
	struct second_struct extended[5];
	struct third_extended_inner_struct {
		int a;
	} third_extended_inner[10], third_extended_inner2;
	struct second_struct e2, e3, e4;
};

typedef struct sixth_struct {
	int a;
} sixth, sixth2, sixth3[3];

typedef enum third_enum {
	THIRD_ONE = 0b1111
} third1, third2, third3;

typedef struct fn_type_struct {
	int a;
	int b;
} fn_type;

typedef struct fn_table_struct {
	struct fn_type_struct type;
	void* fn;
} fn_table;

// enum defined with a value that is an expression (eg. ONE = 1 + 1)
enum ComplexEnum1 {
	ONE = 1 + 1
};

// no name struct
typedef struct {
	float value;
} no_name_struct;

// no name struct
typedef struct {
	float value;
};

// typedef of a struct with a : number
// emit_il:expect-fallback
// emit_il:pattern bit field b is not supported in IL
// emit_il:pattern bit field c is not supported in IL
typedef struct BitFieldStruct {
	int a;
	int b : 1;
	long c : 1, d : 2;
} BitFieldStruct;

typedef struct WithUnionStruct {
	union third_union mine;
	volatile union third_union mine2;
	tunion mine3;
};

typedef struct full_struct_name {
	int a;
} full_struct_name1, full_struct_name2;

// emit_il:pattern .field public class full_struct_name  a
// emit_il:pattern .field public class full_struct_name  b
// emit_il:pattern .field public class full_struct_name  c
typedef struct using_full_struct {
	full_struct_name1 a;
	full_struct_name2 b;
	struct full_struct_name c;
} using_full_struct;

// Struct with flexible array member
// emit_il:pattern .field public int32  count
// emit_il:pattern .field public int32[]  data
typedef struct FlexArrayStruct {
	int count;
	int data[];
} FlexArrayStruct;

// Zero-length array (GCC extension)
// emit_il:pattern .field public int32  size
// emit_il:pattern .field public int32[]  items
typedef struct ZeroLengthStruct {
	int size;
	int items[0];
} ZeroLengthStruct;

// Struct with const members
// emit_il:pattern .field public initonly int32 id
// emit_il:pattern .field public int32  'value'
typedef struct ConstMemberStruct {
	const int id;
	int value;
} ConstMemberStruct;

// Typedef of primitive types
typedef int Integer;
typedef unsigned long ULong;
typedef unsigned int UInt;
typedef char Char;
typedef float Float;
typedef double Double;

// Typedef with multiple names in one declaration
typedef struct MultiName {
	int value;
} MultiName1, MultiName2, *MultiName3;

// Typedef of arrays
typedef int IntArray10[10];
typedef char* StringArray[5];
typedef double DoubleMatrix[3][3];

// Opaque typedef (forward declaration)
typedef struct OpaqueStruct OpaqueStruct;

// Pointer to opaque struct
// emit_il:pattern ldnull
// emit_il:pattern ret
OpaqueStruct* OpaquePointerFunction() {
	return NULL;
}

// Complete the opaque struct
struct OpaqueStruct {
	int hidden_value;
};

// Typedef of function type
typedef int BinaryFunction(int, int);

// Using function typedef
// emit_il:expect-fallback
int UseFunctionTypedef(BinaryFunction* func, int a, int b) {
	return func(a, b);
}

// Incomplete types
extern int incomplete_array[];

// Incomplete struct type
struct IncompleteStruct;

// Pointer to incomplete struct
// emit_il:pattern ldnull
// emit_il:pattern ret
struct IncompleteStruct* IncompletePointer() {
	return NULL;
}

// Complete the struct
struct IncompleteStruct {
	int completed_value;
};

// emit_il:expect-fallback
int UseCompletedStruct() {
	struct IncompleteStruct s;
	s.completed_value = 42;
	return s.completed_value;
}

// emit_il:pattern stfld int32 class second_struct::a
// emit_il:pattern stfld float32 class second_struct::b
// emit_il:pattern ldfld int32 class second_struct::a
int StructLayoutFunction() {
	struct second_struct s;
	s.a = 42;
	s.b = 1.0f;
	return s.a;
}

// _Bool type (C99)
// emit_il:pattern stloc flag
// emit_il:pattern ldloc flag
_Bool BoolFunction1() {
	_Bool flag = 1;
	return flag;
}

// emit_il:pattern stloc result
// emit_il:pattern brfalse
_Bool BoolFunction2() {
	_Bool result = 0;
	if (1 > 0) {
		result = 1;
	}
	return result;
}

// emit_il:pattern ldloc b
// emit_il:pattern stloc i
int BoolToIntFunction() {
	_Bool b = 1;
	int i = b;
	return i;
}

// Bit-field edge cases

// Zero-width bit-field for alignment
typedef struct BitFieldAlignment {
	int a : 3;
	int : 0;
	int b : 5;
} BitFieldAlignment;

// Unnamed bit-fields for padding
typedef struct BitFieldPadding {
	int a : 3;
	int : 5;
	int b : 2;
} BitFieldPadding;

// Signed vs unsigned bit-fields
typedef struct SignedBitFields {
	signed int s : 3;
	unsigned int u : 3;
	int plain : 3;
} SignedBitFields;

// emit_il:expect-fallback
int BitFieldSignedFunction() {
	SignedBitFields bf;
	bf.s = -1;
	bf.u = 7;
	bf.plain = 3;
	return bf.s + bf.u + bf.plain;
}

// Bit-field with different widths
typedef struct VariableBitWidths {
	unsigned int b1 : 1;
	unsigned int b2 : 2;
	unsigned int b4 : 4;
	unsigned int b8 : 8;
	unsigned int b16 : 16;
} VariableBitWidths;

// Adjacent bit-fields
typedef struct AdjacentBitFields {
	unsigned int a : 1;
	unsigned int b : 1;
	unsigned int c : 1;
	unsigned int d : 1;
} AdjacentBitFields;

// emit_il:expect-fallback
int AdjacentBitFieldFunction() {
	AdjacentBitFields bf;
	bf.a = 1;
	bf.b = 0;
	bf.c = 1;
	bf.d = 0;
	return bf.a + bf.b + bf.c + bf.d;
}

// Bit-fields with char and short
typedef struct SmallBitFields {
	unsigned char c : 3;
	unsigned short s : 7;
} SmallBitFields;

// Maximum width bit-field
typedef struct MaxWidthBitField {
	unsigned int full : 32;
} MaxWidthBitField;

// emit_il:expect-fallback
int MaxWidthBitFieldFunction() {
	MaxWidthBitField bf;
	bf.full = 0xFFFFFFFF;
	return bf.full == 0xFFFFFFFF ? 1 : 0;
}

// ========== Struct Layout, Packing, and Alignment ==========

// Default padding behavior
typedef struct DefaultPadded {
	char c;
	int i;
	char c2;
} DefaultPadded;

// Struct with natural alignment
typedef struct NaturalAlignment {
	char c1;
	char c2;
	char c3;
	char c4;
	int i;
} NaturalAlignment;

// Struct with no padding needed
typedef struct NoPadding {
	int a;
	int b;
	int c;
} NoPadding;

// Struct with different type sizes
typedef struct MixedSizes {
	char c;
	short s;
	int i;
	long long ll;
} MixedSizes;

// Pragma pack - tightly packed struct (1-byte alignment)
#pragma pack(push, 1)
typedef struct Packed1 {
	char c;
	int i;
	char c2;
} Packed1;
#pragma pack(pop)

// Pragma pack with 2-byte alignment
#pragma pack(push, 2)
typedef struct Packed2 {
	char c;
	int i;
	short s;
} Packed2;
#pragma pack(pop)

// Pragma pack with 4-byte alignment
#pragma pack(push, 4)
typedef struct Packed4 {
	char c;
	long long ll;
	char c2;
} Packed4;
#pragma pack(pop)

// Nested pragma pack
#pragma pack(push, 1)
typedef struct OuterPacked {
	char c;
	struct InnerPacked {
		int i;
		char c;
	} inner;
	short s;
} OuterPacked;
#pragma pack(pop)

// Multiple packed structs
#pragma pack(push, 1)
typedef struct PackedA {
	char c;
	int i;
} PackedA;

typedef struct PackedB {
	short s;
	long long ll;
} PackedB;
#pragma pack(pop)

// Pragma pack with array members
#pragma pack(push, 1)
typedef struct PackedArray {
	char c;
	int arr[3];
	char c2;
} PackedArray;
#pragma pack(pop)

// Pragma pack with pointer members
#pragma pack(push, 1)
typedef struct PackedPointer {
	char c;
	int* ptr;
	char c2;
} PackedPointer;
#pragma pack(pop)

// Struct reordering for better packing
typedef struct PoorlyOrdered {
	char c1;
	int i1;
	char c2;
	int i2;
	char c3;
} PoorlyOrdered;

typedef struct WellOrdered {
	int i1;
	int i2;
	char c1;
	char c2;
	char c3;
} WellOrdered;

// Struct with trailing padding
typedef struct TrailingPadding {
	int i;
	char c;
} TrailingPadding;

// Packed item struct
#pragma pack(push, 1)
typedef struct PackedItem {
	char type;
	int value;
} PackedItem;
#pragma pack(pop)

// Pragma pack affects nested structs
#pragma pack(push, 1)
typedef struct PackedOuter {
	char c;
	struct PackedInner {
		int i;
		short s;
	} inner;
} PackedOuter;
#pragma pack(pop)

// Pragma pack push/pop nesting
#pragma pack(push, 4)
typedef struct Outer4 {
	char c;
	#pragma pack(push, 1)
	struct Inner1 {
		int i;
	} inner;
	#pragma pack(pop)
	int i;
} Outer4;
#pragma pack(pop)

// Struct with union member (affects size)
typedef struct StructWithUnion {
	char c;
	union {
		int i;
		float f;
		long long ll;
	} u;
	char c2;
} StructWithUnion;

// Demonstrating padding between members
typedef struct PaddingDemo {
	char c1;
	int i1;
	char c2;
	short s1;
	char c3;
	long long ll1;
} PaddingDemo;

// Enum constants in expressions
// emit_il:pattern ldc.i4 0x1
// emit_il:pattern ceq
// emit_il:pattern brfalse
int EnumComparisonFunction(int val) {
	if (val == SECOND_ONE) return 1;
	if (val == SECOND_TWO) return 2;
	return 0;
}

// Enum arithmetic
// emit_il:pattern ldc.i4 0x3
// emit_il:pattern add
int EnumArithmeticFunction() {
	int a = SECOND_THREE + 1;
	return a;
}

