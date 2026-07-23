#include <stdlib.h>

// emit_il:file validate

typedef enum EnumTypeEnum {
	ENUM_TYPE_A,
	ENUM_TYPE_B,
	ENUM_TYPE_C
} EnumType;

typedef struct StructTypeStruct {
	int a;
	char b;
	float c;
	double d;
	long e;
	short f;
	unsigned g;
	signed h;
	void* i;
	volatile int j;
	const int k;
	enum EnumTypeEnum l;
} StructType;

// forward declaration
void SwitchFunction(int a);

// global variables
// of each type
static long long g_static = 0;
extern int g_extern;
int g_a = 0, g_a2 = 100;
char g_b = 'a';
float g_c = 0.0f;
double g_d = 0.0;
long g_e = 0;
short g_f = 0;
unsigned g_g = 0;
signed g_h = 1;
void* g_i = NULL;
volatile int g_j = 0;
const int g_k = 0;
enum g_l { A, B, C };
struct g_m { int a; };
union g_n { int a; };
long long g_l = 0;
unsigned int g_m = 0;
const char g_chr = 'a';

// emit_il:pattern stloc c
// emit_il:pattern stloc e
int AutoFunction() {
    auto a = 0;
    auto b = 1;
    auto c = a + b;
    auto d = a++;
    auto e = c = a+1;
    return c;
}

// emit_il:pattern br label
void GotoFunction() {
    goto label;
label:
    return;
}

void GotoBackwardFunction() {
    int a = 0;
label:
    a += a + 1;
    goto label;
    return;
}

// emit_il:pattern brtrue logical_true_
// emit_il:pattern brfalse logical_false_
int IfFunction(int a) {
    if (a < 10) {
        return 0;
    }
    else if (a == 0 || a < 0) {
        return -1;
    }
    else if ((a != 0 && a > 0) || a == 10) return a + 1;
    else if (a != 0 || (a > 0 && a == 10)) {
        return 1;
    }
    else if ((a < 20 && a + 1 == 9) || 10 == a)
        return 1;
    else if ((a + 1) == 0) return 0;
    else
    {
        return 2;
    }
}

int IfFunction2(int a) {
    if ((a == 0 && a < 0) || (a == 1 && a >= 0)) return 10;
    else return 0;
}

int IfFunction3() {
    int a = 0;
    if (a == 0) {
        a++;
        return 1;
    }
    else {
        if (a == 1) {
            return 2;
        }
    }

    return 3;
}

// emit_il:pattern ldc.i4 0x61
// emit_il:pattern or
void SwitchFunction(int a) {
    int b = 0;
    switch (a + 1) {
		case 0:
			break;
        case 'a':
			break;
        case 1:
        case 2:
            return;
		default:
			break;
	}
}

void TypeFunction() {
    int a = 0;
    char b = 'a';
    float c = 0.0f;
    double d = 0.0;
    long e = 0;
    short f = 0;
    unsigned g = 0;
    signed h = 0;
    void* i = NULL;
    volatile int j = 0;
    const int k = 0;
    enum l { A, B, C };
    struct m { int a; } m_inst;
    union n { int a; } n1, n2, n3;
    long long l = 0;
    unsigned int m = 0;
    const char chr = 'a';
    register int ir = 10;
    const char* str = "hello";
    struct m m2;
}

void TypeFunction2(
    int a, 
    char b,
    float c,
    double d, 
    long l,
    short f,
    unsigned g,
    signed h,
    void* i,
    const int k,
    long long ll,
    unsigned int m,
    const char chr) {
}

void WhileFunction() {
	int a = 0;
	while(a < 10) {
        if (a < 5) {
            a+=1;
            continue;
        }
        break;
	}
}

// emit_il:pattern brfalse while_end_
int WhileFunction2() {
    int a = 0;
    while (a < 10) a++;
    return a;
}

// emit_il:pattern brfalse do_while_end_
void DoFunction() {
	int a = 0;
	do {
		a+=1;
	} while(a < 10);
}

void SwitchFunction2(int a) {
    while (1) {
        switch (a + 1) {
        case 0:
        case 1:
            break;
        case 2:
            continue;
        case 3:
            return;
        default:
            break;
        }
    }
}

void ForFunction() {
	for (int i = 0, j = 20; i < 10; i+=1, j-=1) {
		continue;
	}
}

void ForFunction2() {
    for (int i = 0; i < 10; ++i) {
        if (i == 0) break;
    }
}

void ForFunction3() {
    for (int i = 0; i < 10; i++) continue;
    return 1;
}

void ForFunction4() {
	for (int i = 0; i < 10; i++) {
		for(int j=0; j<10; j++) {
            int a = i * j;
            int b = j;
            continue;
		}
        continue;
	}
}

// emit_il:pattern ldc.i4 0x4
void SizeOfFunction() {
	int a = 0;
	int b = sizeof(a);
}

// sizeof with expressions
void SizeOfExpressionFunction() {
	int a = 10;
	int b = sizeof(a + 5);
	int c = sizeof(a * 2 + 1);
}

// sizeof with types
void SizeOfTypesFunction() {
	int s1 = sizeof(int);
	int s2 = sizeof(char);
	int s3 = sizeof(float);
	int s4 = sizeof(double);
	int s5 = sizeof(long);
	int s6 = sizeof(short);
	int s7 = sizeof(long long);
}

// sizeof with pointers
// emit_il:pattern ldc.i4 0x8
void SizeOfPointerFunction() {
	int s1 = sizeof(void*);
	int s2 = sizeof(int*);
	int s3 = sizeof(char*);
	int s4 = sizeof(int**);
}

// sizeof with arrays
// emit_il:validate
// emit_il:pattern ldc.i4 0x28
// emit_il:pattern ldc.i4 0x4
void SizeOfArrayFunction() {
	int arr[10];
	int size = sizeof(arr);
	int elem_size = sizeof(arr[0]);
	int length = sizeof(arr) / sizeof(arr[0]);
}

// sizeof with structs
typedef struct SizeTestStruct {
	int a;
	char b;
	double c;
} SizeTestStruct;

void SizeOfStructFunction() {
	SizeTestStruct s;
	int size = sizeof(s);
	int type_size = sizeof(SizeTestStruct);
}

// sizeof in expressions
void SizeOfInExpressionFunction() {
	int arr[sizeof(int) * 2];
	int x = 10 + sizeof(float);
}

// sizeof with casts
void SizeOfCastFunction() {
	int s = sizeof((int)3.14);
	int s2 = sizeof((char*)NULL);
}

void SwitchFunction3(int a) {
    switch (a) {
    case 0:
    {
        	int b = 0;
		break;
    }
    case 1:
    case 2:
        return 1;
    default:
    {
        break;
    }
    }
    return 2;
}

void ForFunction5() {
    int i = 0;
    for (;;) {
        i++;
        if (i == 10) break;
	}
}

void ForFunction6() {
	int i = 0;
	for (i=10;;) {
		i++;
		if (i == 10) break;
		else continue;
	}
}

// Nested loops with shared variables
void NestedLoopSharedVarFunction() {
	int sum = 0;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			sum += i * j;
		}
	}
}

// Loop with multiple break conditions
void MultipleBreakLoopFunction() {
	for (int i = 0; i < 100; i++) {
		if (i == 10) break;
		if (i == 20) break;
		if (i == 30) break;
	}
}

// Loop with multiple continue
void MultipleContinueLoopFunction() {
	int count = 0;
	for (int i = 0; i < 10; i++) {
		if (i % 2 == 0) continue;
		if (i > 7) continue;
		count++;
	}
}

// do-while with complex condition
void ComplexDoWhileFunction() {
	int a = 0, b = 10;
	do {
		a++;
		b--;
	} while (a < 5 && b > 5);
}

// Infinite loop with break
void InfiniteLoopBreakFunction() {
	int counter = 0;
	while (1) {
		counter++;
		if (counter >= 10) break;
	}
}

void InfiniteForLoopFunction() {
	int i = 0;
	for (;;) {
		i++;
		if (i >= 5) break;
	}
}

// Loop variable shadowing
void LoopVariableShadowFunction() {
	int i = 100;
	for (int i = 0; i < 5; i++) {
		int j = i;
	}
}

// Nested break and continue
void NestedBreakContinueFunction() {
	for (int i = 0; i < 10; i++) {
		for (int j = 0; j < 10; j++) {
			if (j == 5) continue;
			if (i == 8) break;
		}
	}
}

// While with assignment in condition
void WhileAssignmentConditionFunction() {
	int x = 10;
	int y;
	while ((y = x--) > 0) {
		continue;
	}
}

void SwitchFunction4(int a) {
	switch (a) {
	case 0:
		break;
	case 1:
		return;
	default: ;
	}
}

void MultipleScopes() {
    int a = 0;
    {
        int b = 1;
        {
            int c = 2;
            a += b + c;
        }
        a += b;
    }
    a++;
	return a;
}

// emit_il:pattern stloc sum
int MultipleScopes2() {
    int sum = 0;
    {
        int a = 10;
        sum += a;
    }
    {
        int a = 1;
        sum += a;
    }
    return sum;
}

// case statement as an expression (eg. sizeof(void*) * 2)
int ComplexCaseSwitchFunction() {
    int a = 0;
    switch (a) {
    case sizeof(void*) * 2:
        return 0;
    }
    return 1;
}

// restrict keyword (C99)
// emit_il:expect-fallback
void RestrictPointerFunction(int *restrict p1, int *restrict p2) {
	*p1 = 10;
	*p2 = 20;
}

// emit_il:expect-fallback
int RestrictPointerFunction2(int *restrict dest, const int *restrict src, int n) {
	for (int i = 0; i < n; i++) {
		dest[i] = src[i];
	}
	return n;
}

// emit_il:expect-fallback
void RestrictPointerFunction3(char *restrict s1, const char *restrict s2) {
	while (*s2) {
		*s1++ = *s2++;
	}
	*s1 = '\0';
}

// _Static_assert (C11)
_Static_assert(sizeof(int) >= 4, "int must be at least 4 bytes");
_Static_assert(sizeof(void*) >= 4, "pointers must be at least 4 bytes");

void StaticAssertFunction() {
	_Static_assert(sizeof(char) == 1, "char must be 1 byte");
	_Static_assert(1 + 1 == 2, "basic math must work");
}

typedef struct AssertedStruct {
	int a;
	char b;
	_Static_assert(sizeof(int) == 4, "int should be 4 bytes");
} AssertedStruct;

