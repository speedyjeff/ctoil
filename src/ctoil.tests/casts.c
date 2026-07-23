#include <stdlib.h>

// emit_il:file validate

// emit_il:pattern ldarg a
// emit_il:pattern conv.i4
int CastFunction1(double a) {
	return (int)a;
}

// emit_il:pattern conv.u4
int CastFunction2() {
	unsigned int a = (unsigned int)1.5;
	return a;
}

// emit_il:pattern call int32 Global::CastFunction1(float64)
// emit_il:pattern conv.r8
// emit_il:pattern conv.i4
int CastFunction3() {
	double d = (double)(int)CastFunction1(1.3);
	return (int)d;
}

// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern add
int CastFunction4(int a, int b) {
		return (int)(a + b);
}

// emit_il:pattern ldc.i4 0x64
// emit_il:pattern mul
// emit_il:pattern conv.r4
// emit_il:pattern div
int CastFunction5(int a, int b) {
	float f = (float)(100 * a) / (float)b;
}

// emit_il:pattern pop
// emit_il:pattern ldstr ""
int CastFunction6() {
	char* chr = (char*)malloc(6);
	free(chr);
	return 0;
}

typedef struct {
	int a;
	int b;
} my_struct;

// emit_il:pattern newobj instance void class my_struct::.ctor()
// emit_il:pattern stfld int32 class my_struct::a
// emit_il:pattern stfld int32 class my_struct::b
int CastFunction7() {
	my_struct* s = (my_struct*)malloc(sizeof(my_struct));
	if (s == NULL) return -1;
	s->a = 1;
	s->b = 2;
	free(s);
	return 0;
}

typedef struct node_struct {
	int data;
	struct node_struct* next;
} node;

// emit_il:pattern newobj instance void class node_struct::.ctor()
// emit_il:pattern stfld int32 class node_struct::data
// emit_il:pattern stfld class node_struct class node_struct::next
int CastFunction8() {
	node* n = (struct node_struct*)malloc(sizeof(node));
	if (n == NULL) return -1;
	n->data = 1;
	n->next = NULL;
	free(n);
	return 0;
}

// emit_il:expect-fallback
int CastFunction9() {
	int a = 0;
	int* b = &a;
	int** c = &b;
	void** d = (void**)c;
	int*** e = (int***)&d;
	return ***e;
}

// emit_il:pattern call int32 Global::CastFunction9()
// emit_il:pattern call int32 Global::CastFunction4(int32, int32)
int CastFunction10() {
	int ret = CastFunction4((int)0.6, CastFunction9());
	return ret;
}

// emit_il:expect-fallback
int CastFunction11() {
	struct node_struct* l = (struct node_struct*)malloc(sizeof(node));
	if (l == NULL) return -1;
	void* delta_child = ((struct node_struct*)l->next)->next;
	return 0;
}

// cast with a second type being a keyword
// todo - there is something odd on how the cast is ast encoded
// emit_il:pattern ldc.i4 0x4
int MultiTypeCastFunction() {
	int a = 0;
	return (int volatile)sizeof(a);
}

// todo - there is something odd on how the cast is ast encoded
typedef int my_int;
// emit_il:skip
int ComplexCastFunction2() {
	return (my_int volatile)0;
}
