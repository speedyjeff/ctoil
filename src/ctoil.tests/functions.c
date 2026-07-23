#include "stdlib.h"

// emit_il:file validate

// function pointers only work within IL if defined seperately (as a delegate)
typedef void (*function_pointer_t)(int);
typedef int* (*function_pointer2_t)(int, int);

typedef struct tree_node_struct {
	int value;
	void (*function_pointer)(int);
	function_pointer_t function_pointer2;
	struct tree_node_struct* left;
	struct tree_node_struct* right;
} tree_node;

tree_node* Function1() {
	return NULL;
}

// emit_il:pattern call class tree_node_struct Global::Function1()
// emit_il:pattern ldfld int32 class tree_node_struct::'value'
int Function2() {
	int value = Function1()->value;
	return value;
}

tree_node* Function3() {
	if (Function2() == 0) {
		return Function1();
	}
	return NULL;
}

// emit_il:pattern brfalse while_end_
int Function4() {
	while (Function2() == 0) {
		continue;
	}
	return 1;
}

int Function6() {
	for (int i = 0; i < Function2(); i += Function4()) {
	}
	return 0;
}

// emit_il:pattern call int32 Global::Function2()
// emit_il:pattern brfalse if_false_
int Function7() {
	switch (Function2()) {
	case 1: return 1;
	case 2: return 3;
	default: return 0;
	}
}

void FunctionType4() {}

// emit_il:pattern ldc.i4 0x8
int Function8(const char* text) {
	return sizeof(text);
}

int Function9() {
	return Function8("this is a string");
}

void Function10(char chr, int i, double d) {
}

// emit_il:pattern call void Global::Function10(char, int32, float64)
unsigned int Function11() {
	Function10('a', 1, 1.0);
	return 0;
}

char Function12(int a, int b) {
	return 'a';
}

double Function13(char chr, int a) {
	return 1.0;
}

// emit_il:pattern call uint32 Global::Function11()
// emit_il:pattern call char Global::Function12(int32, int32)
// emit_il:pattern call float64 Global::Function13(char, int32)
int Function14() {
	Function13(
		Function12(
			1, 
			Function11(
				)
			), 
		2);

	return 0;
}

int Function15() {
	char chr = 'a';
	double d = Function13(chr, 1000);
	return 0;
}

// emit_il:skip
void Function16() {
	tree_node* node = Function1();
	node->function_pointer2(1);
}

// emit_il:expect-fallback
void Function17() {
	int a = 100;
	int * b = &a;
	Function12(*b, 100);
}

typedef struct sample_struct {
	void (*fn_ptr)(int);
} sample;

void Function18(int a) {
	return a;
}

// emit_il:expect-fallback
sample* Function19() {
	sample* s = (sample*)malloc(sizeof(sample));
	if (s == NULL) return NULL;
	s->fn_ptr = &Function18;
	return s;
}

// emit_il:skip
int Function5() {
	if (Function19()->fn_ptr) {
		Function19()->fn_ptr(1);
	}
	return 0;
}

int* VoidFunction(void) {
	// this is a void function
	return NULL;
}

void EmptyFunction() {
	// this is an empty function
	;
}

// ========== Inline Functions ==========

// Basic inline function
inline int InlineAddFunction(int a, int b) {
	return a + b;
}

// Static inline function
static inline int StaticInlineMultiply(int x, int y) {
	return x * y;
}

// Inline function with complex logic
inline int InlineMaxFunction(int a, int b) {
	if (a > b) return a;
	return b;
}

// Inline function calling another inline
inline int InlineChainedFunction(int x) {
	return InlineAddFunction(x, StaticInlineMultiply(x, 2));
}

// Using inline functions
// emit_il:pattern call int32 Global::InlineAddFunction(int32, int32)
int UseInlineFunction() {
	int result = InlineAddFunction(5, 10);
	return result;
}

// emit_il:pattern call int32 Global::StaticInlineMultiply(int32, int32)
int UseStaticInlineFunction() {
	return StaticInlineMultiply(3, 7);
}

// emit_il:pattern call int32 Global::InlineMaxFunction(int32, int32)
int UseInlineMaxFunction() {
	int a = 10, b = 20;
	return InlineMaxFunction(a, b);
}

// emit_il:pattern call int32 Global::InlineChainedFunction(int32)
int UseChainedInlineFunction() {
	return InlineChainedFunction(5);
}

// Inline function with pointers
// emit_il:expect-fallback
static inline void InlineSwap(int* a, int* b) {
	int temp = *a;
	*a = *b;
	*b = temp;
}

// emit_il:expect-fallback
void UseInlineSwap() {
	int x = 5, y = 10;
	InlineSwap(&x, &y);
}

// emit_il:skip
void FunctionWithStructDef(struct { struct { double value; } value; } arg) {
	return;
}

// Inline function with loops
inline int InlineSumArray(int* arr, int size) {
	int sum = 0;
	for (int i = 0; i < size; i++) {
		sum += arr[i];
	}
	return sum;
}

// emit_il:expect-fallback
int UseInlineSumArray() {
	int arr[] = {1, 2, 3, 4, 5};
	return InlineSumArray(arr, 5);
}

// Inline function returning struct
typedef struct Point {
	int x;
	int y;
} Point;

inline Point InlineMakePoint(int x, int y) {
	Point p;
	p.x = x;
	p.y = y;
	return p;
}

// emit_il:pattern call class Point Global::InlineMakePoint(int32, int32)
// emit_il:pattern ldfld int32 class Point::x
// emit_il:pattern ldfld int32 class Point::y
// emit_il:pattern add
int UseInlineMakePoint() {
	Point p = InlineMakePoint(10, 20);
	return p.x + p.y;
}

// Inline function with recursion (may not actually inline)
inline int InlineFactorial(int n) {
	if (n <= 1) return 1;
	return n * InlineFactorial(n - 1);
}

// emit_il:pattern call int32 Global::InlineFactorial(int32)
int UseInlineFactorial() {
	return InlineFactorial(5);
}

// Inline function in header style (extern inline)
extern inline int ExternInlineFunction(int x);

inline int ExternInlineFunction(int x) {
	return x * x;
}

// emit_il:pattern call int32 Global::ExternInlineFunction(int32)
int UseExternInline() {
	return ExternInlineFunction(7);
}

// Multiple inline functions
static inline int InlineDouble(int x) { return x * 2; }
static inline int InlineTriple(int x) { return x * 3; }
static inline int InlineQuadruple(int x) { return x * 4; }

// emit_il:pattern call int32 Global::InlineDouble(int32)
// emit_il:pattern call int32 Global::InlineTriple(int32)
// emit_il:pattern call int32 Global::InlineQuadruple(int32)
int UseMultipleInlines() {
	int a = 5;
	return InlineDouble(a) + InlineTriple(a) + InlineQuadruple(a);
}

// Inline with conditional compilation
#ifdef USE_INLINE
inline int ConditionalInline(int x) {
	return x + 1;
}
#else
int ConditionalInline(int x) {
	return x + 1;
}
#endif

// emit_il:pattern call int32 Global::ConditionalInline(int32)
int UseConditionalInline() {
	return ConditionalInline(10);
}

