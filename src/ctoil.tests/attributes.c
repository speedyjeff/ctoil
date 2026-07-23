#include <stdlib.h>

// emit_il:file validate

// Note: Many attributes are compiler-specific (GCC, Clang, MSVC)
// Some may not work on all platforms

// __attribute__((noreturn)) - function never returns
#ifdef __GNUC__
__attribute__((noreturn))
#endif
// emit_il:pattern call void PALIL::exit(int32)
void NoReturnFunction() {
	exit(1);
}

// __attribute__((const)) - pure function, no side effects
#ifdef __GNUC__
__attribute__((const))
#endif
// emit_il:pattern ldarg x
// emit_il:pattern ldarg x
// emit_il:pattern mul
int ConstAttributeFunction(int x) {
	return x * x;
}

// __attribute__((pure)) - function only reads globals
#ifdef __GNUC__
__attribute__((pure))
#endif
// emit_il:pattern ldarg x
// emit_il:pattern ldc.i4 0x1
// emit_il:pattern add
int PureAttributeFunction(int x) {
	return x + 1;
}

// __attribute__((unused)) - suppress unused warnings
#ifdef __GNUC__
__attribute__((unused))
#endif
static int unused_variable = 42;

#ifdef __GNUC__
__attribute__((unused))
#endif
static void UnusedFunction() {
	return;
}

// __attribute__((deprecated)) - mark as deprecated
#ifdef __GNUC__
__attribute__((deprecated))
#endif
void OldFunction() {
	return;
}

#ifdef __GNUC__
__attribute__((deprecated("Use NewFunction instead")))
#endif
void OldFunctionWithMessage() {
	return;
}

// __attribute__((always_inline)) - force inlining
#ifdef __GNUC__
__attribute__((always_inline))
#endif
inline int AlwaysInlineFunction(int x) {
	return x * 2;
}

// __attribute__((noinline)) - prevent inlining
#ifdef __GNUC__
__attribute__((noinline))
#endif
int NoInlineFunction(int x) {
	return x + 1;
}

// __attribute__((aligned)) - specify alignment
#ifdef __GNUC__
__attribute__((aligned(16)))
#endif
int aligned_variable;

typedef struct
#ifdef __GNUC__
__attribute__((aligned(32)))
#endif
AlignedStruct {
	int a;
	char b;
} AlignedStruct;

// __attribute__((packed)) - no padding in struct
#ifdef __GNUC__
typedef struct __attribute__((packed)) PackedStruct {
	char c;
	int i;
	char c2;
} PackedStruct;
#endif

int PackedStructSizeFunction() {
#ifdef __GNUC__
	return sizeof(PackedStruct);
#else
	return 0;
#endif
}

// __attribute__((format)) - printf-like format checking
#ifdef __GNUC__
__attribute__((format(printf, 1, 2)))
#endif
void PrintfLikeFunction(const char* fmt, ...) {
	return;
}

// __attribute__((malloc)) - returns unaliased pointer
#ifdef __GNUC__
__attribute__((malloc))
#endif
// void* malloc now maps to object, so newobj object::.ctor() is valid.
// emit_il:pattern newobj
void* MallocLikeFunction(int size) {
	return malloc(size);
}

// __attribute__((hot)) - frequently called
#ifdef __GNUC__
__attribute__((hot))
#endif
// emit_il:pattern ldarg x
// emit_il:pattern ldarg x
// emit_il:pattern mul
// emit_il:pattern ldarg x
// emit_il:pattern add
int HotFunction(int x) {
	return x * x + x;
}

// __attribute__((cold)) - rarely called
#ifdef __GNUC__
__attribute__((cold))
#endif
void ColdFunction() {
	return;
}

// __attribute__((constructor)) - run before main
#ifdef __GNUC__
__attribute__((constructor))
#endif
void ConstructorFunction() {
	return;
}

// __attribute__((destructor)) - run after main
#ifdef __GNUC__
__attribute__((destructor))
#endif
void DestructorFunction() {
	return;
}

// __attribute__((visibility)) - symbol visibility
#ifdef __GNUC__
__attribute__((visibility("default")))
#endif
void PublicFunction() {
	return;
}

#ifdef __GNUC__
__attribute__((visibility("hidden")))
#endif
void HiddenFunction() {
	return;
}

// __attribute__((weak)) - weak symbol
#ifdef __GNUC__
__attribute__((weak))
#endif
void WeakFunction() {
	return;
}

// __attribute__((alias)) - function alias
#ifdef __GNUC__
void OriginalFunction() {
	return;
}

void AliasFunction() __attribute__((alias("OriginalFunction")));
#endif

// __attribute__((section)) - place in specific section
#ifdef __GNUC__
__attribute__((section(".custom_section")))
#endif
int custom_section_var = 42;

// Multiple attributes
#ifdef __GNUC__
__attribute__((const, always_inline))
#endif
inline int MultiAttributeFunction(int x) {
	return x * x;
}

// __attribute__((warn_unused_result)) - warn if return ignored
#ifdef __GNUC__
__attribute__((warn_unused_result))
#endif
int ImportantReturnFunction() {
	return 42;
}

// MSVC-specific attributes
#ifdef _MSC_VER

// __declspec(dllexport) - export from DLL
__declspec(dllexport) void ExportedFunction() {
	return;
}

// __declspec(dllimport) - import from DLL
__declspec(dllimport) void ImportedFunction();

// __declspec(noinline) - prevent inlining
__declspec(noinline) void MSVCNoInline() {
	return;
}

// __declspec(noreturn) - function doesn't return
__declspec(noreturn) void MSVCNoReturn() {
	exit(0);
}

// __declspec(align) - alignment
__declspec(align(16)) int msvc_aligned_var;

#endif

// Standard C attributes (C23/C2x)
// [[nodiscard]] - warn if return value ignored
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202000L
[[nodiscard]]
#endif
int NodiscardFunction() {
	return 42;
}

// [[maybe_unused]] - suppress unused warnings
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202000L
[[maybe_unused]]
#endif
static int maybe_unused_var = 100;

// [[deprecated]] - mark as deprecated
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202000L
[[deprecated("Use newer function")]]
#endif
void DeprecatedFunction() {
	return;
}

// [[fallthrough]] - intentional fallthrough in switch
void FallthroughSwitchFunction(int x) {
	switch (x) {
		case 1:
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202000L
			[[fallthrough]];
#endif
		case 2:
			break;
		default:
			break;
	}
}

// Using attributes
// emit_il:pattern call int32 Global::ConstAttributeFunction(int32)
// emit_il:pattern call int32 Global::AlwaysInlineFunction(int32)
// emit_il:pattern call int32 Global::NoInlineFunction(int32)
int UseAttributeFunctions() {
	int result = ConstAttributeFunction(5);
	result += AlwaysInlineFunction(10);
	result += NoInlineFunction(3);
	return result;
}

void UseDeprecatedFunction() {
	OldFunction();
}
