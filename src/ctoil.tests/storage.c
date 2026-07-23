#include <stdlib.h>

// emit_il:file validate

// File scope static
static int g_file_static = 100;

// emit_il:pattern ldsfld int32 Global::g_file_static
static int FileStaticFunction() {
	return g_file_static;
}

// Function scope static
// emit_il:pattern add
// emit_il:pattern stloc counter
int FunctionStaticFunction() {
	static int counter = 0;
	counter++;
	return counter;
}

int CallFunctionStaticMultiple() {
	int a = FunctionStaticFunction();
	int b = FunctionStaticFunction();
	int c = FunctionStaticFunction();
	return c;
}

// Static array in function
// emit_il:expect-fallback
int StaticArrayFunction() {
	static int arr[5] = {1, 2, 3, 4, 5};
	arr[0]++;
	return arr[0];
}

// Extern declaration
extern int g_extern_var;

int ExternFunction() {
	return g_extern_var;
}

// Extern function declaration
extern int ExternalFunction();

// Static vs non-static global
static int g_static_global = 10;
int g_non_static_global = 20;

int StaticGlobalFunction() {
	return g_static_global;
}

int NonStaticGlobalFunction() {
	return g_non_static_global;
}

// Multiple static variables
static int g_static1 = 1;
static int g_static2 = 2;
static int g_static3 = 3;

// emit_il:pattern ldsfld int32 Global::g_static1
// emit_il:pattern add
int MultipleStaticFunction() {
	return g_static1 + g_static2 + g_static3;
}

// Static function
static int InternalHelper() {
	return 42;
}

// emit_il:pattern call int32 Global::InternalHelper()
int UseStaticFunction() {
	return InternalHelper();
}

// Static pointer
static int* g_static_ptr = NULL;

// emit_il:expect-fallback
void StaticPointerFunction() {
	static int val = 100;
	g_static_ptr = &val;
}

// emit_il:expect-fallback
int UseStaticPointer() {
	return *g_static_ptr;
}

// Block scope static
int BlockStaticFunction() {
	int result = 0;
	{
		static int block_static = 0;
		block_static += 10;
		result = block_static;
	}
	return result;
}

// Static struct
typedef struct Counter {
	int count;
} Counter;

static Counter g_static_counter = {0};

// emit_il:skip
void IncrementStaticCounter() {
	g_static_counter.count++;
}

// emit_il:pattern ldsfld class Counter Global::g_static_counter
int GetStaticCounter() {
	return g_static_counter.count;
}

// Static initialization with expression
static int g_calculated = 5 * 4 + 2;

// emit_il:pattern ldsfld int32 Global::g_calculated
int GetCalculatedStatic() {
	return g_calculated;
}

// Static vs auto initialization
void StaticVsAutoInit() {
	static int s = 10;
	int a = 10;
	s++;
	a++;
}

// Static array initialization
static int g_static_arr[3] = {10, 20, 30};

// emit_il:pattern ldsfld int32[] Global::g_static_arr
// emit_il:pattern ldelem.i4
int GetStaticArray() {
	return g_static_arr[1];
}

// Extern with initialization (definition)
int g_extern_defined = 50;

// Multiple extern declarations
extern int g_extern_var2;
extern int g_extern_var2;

// Static in loop
int StaticInLoopFunction() {
	static int call_count = 0;
	call_count++;
	for (int i = 0; i < 5; i++) {
		static int loop_static = 0;
		loop_static++;
	}
	return call_count;
}

// File scope vs block scope collision
static int g_name = 100;

int ScopeCollisionFunction() {
	static int g_name = 200;
	return g_name;
}

int FileScopeFunction() {
	return g_name;
}

// Static const
static const int g_static_const = 999;

// emit_il:pattern ldsfld int32 Global::g_static_const
int GetStaticConst() {
	return g_static_const;
}

// Static volatile
static volatile int g_static_volatile = 0;

void SetStaticVolatile(int val) {
	g_static_volatile = val;
}

// emit_il:pattern volatile.
int GetStaticVolatile() {
	return g_static_volatile;
}
