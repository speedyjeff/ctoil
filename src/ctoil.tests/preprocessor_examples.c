#include <stdlib.h>
#include <stdio.h>

// emit_il:file validate

#define A 1
#define B (10/5)
#undef A
#define Power2(x) x*x  
#define C Power2(2)==4
#define DO_THIS_THING printf("hello")

#define Display3Times(x) \
	printf("%d", x) \
	printf("%d", x) \
	printf("%d", x) \

// emit_il:skip
int PowerFunction(int a) {
	return Power2(a);
}

// expected output: 4
// emit_il:pattern ldc.i4 0x4
int PreprocessorFunction() {
#ifdef A
	#if C
	return 0;
	#else
	return -1;
	#endif
	return 1;
#elnif B
	return 2;
#elif not A
	return 3;
#elif C
	#ifdef A
		#ifndef A
		return -2;
		#endif
	#elif not A
		return -3;
	#endif
	return 4;
#else
	return 5;
#endif
}

// expected output: 1
// emit_il:pattern ldc.i4 0x1
int PreprocessorFunction2() {
#if (2*2 == 4)
	return 0;
#else
	return 1;
#endif
}

// expected output: int a; int c; return -1;
// emit_il:pattern ldc.i4 -1
int PreprocessorFunction3() {
#ifdef C
	int a;
	#ifdef A
	int b;
	#endif
	int c;
	#ifdef A
	return 0;
	#endif
	return -1;
#endif
}

#ifdef C
// emit_il:pattern ldc.i4 0x0
int PreprocessorFunction4() {
	return 0;
}
#else
int PreprocessorFunction4() {
	return 1;
}
#endif

// emit_il:expect-fallback
int PreprocessorFunction5() {
	DO_THIS_THING;
	return 0;
}

typedef enum external_values {
#include "additional.def"
} external_values;

typedef const struct my_struct {
#include "additional.h"
} my_names;

typedef const struct my_struct2 {
#include "additional.h"
} my_names2 = {
#include "additional.h"
};

// emit_il:pattern load enum constant EXTERNAL_ONE
int ArrayInitViaIncludeFunction() {
	int array[] = {
#include "additional.def"
	};
	return array[1];
}

// emit_il:pattern load enum constant EXTERNAL_ONE
int UseIncludedTypeFunction() {
	my_names values = {EXTERNAL_ONE, 1.0f};
	return values.a + (int)values.b;
}
