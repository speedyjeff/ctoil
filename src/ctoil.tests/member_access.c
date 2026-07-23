#include <stdlib.h>

// emit_il:file validate

// Struct definitions for testing
typedef struct Point {
	int x;
	int y;
} Point;

typedef struct Rectangle {
	Point topLeft;
	Point bottomRight;
} Rectangle;

typedef struct Container {
	int values[10];
	int count;
} Container;

typedef struct Node {
	int data;
	struct Node* next;
} Node;

typedef struct Stats {
	int hits;
	int misses;
} Stats;

typedef struct Tracker {
	Stats stats;
	Stats* pstats;
} Tracker;

// Direct member access
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern add
int DirectMemberAccessFunction() {
	Point p;
	p.x = 10;
	p.y = 20;
	return p.x + p.y;
}

// Member access in expressions
// emit_il:pattern ldfld int32 class Point::x
// emit_il:pattern ldfld int32 class Point::y
// emit_il:pattern mul
int MemberAccessExpressionFunction() {
	Point p;
	p.x = 5;
	p.y = 3;
	int result = p.x * 2 + p.y * 3;
	return result;
}

// Member access in conditionals
// emit_il:pattern ldfld int32 class Point::x
// emit_il:pattern ldfld int32 class Point::y
// emit_il:pattern cgt
int MemberAccessConditionalFunction() {
	Point p;
	p.x = 10;
	p.y = 5;
	if (p.x > p.y) {
		return 1;
	}
	return 0;
}

// Chained member access
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern sub
int ChainedMemberAccessFunction() {
	Rectangle r;
	r.topLeft.x = 0;
	r.topLeft.y = 0;
	r.bottomRight.x = 100;
	r.bottomRight.y = 100;
	return r.bottomRight.x - r.topLeft.x;
}

// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern ldfld class Point class Rectangle::topLeft
// emit_il:pattern ldfld int32 class Point::x
int ChainedMemberAccessFunction2() {
	Rectangle r;
	r.topLeft.x = 5;
	int width = r.topLeft.x;
	return width;
}

// Array member access
// emit_il:pattern stelem.i4
// emit_il:pattern ldelem.i4
// emit_il:pattern add
int ArrayMemberAccessFunction() {
	Container c;
	c.count = 5;
	c.values[0] = 10;
	c.values[1] = 20;
	c.values[2] = 30;
	return c.values[0] + c.values[1] + c.values[2];
}

// emit_il:pattern stelem.i4
// emit_il:pattern ldelem.i4
int ArrayMemberAccessFunction2() {
	Container c;
	for (int i = 0; i < 5; i++) {
		c.values[i] = i * 10;
	}
	return c.values[3];
}

// Assignment through member access
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern stfld int32 class Point::x
void AssignmentThroughMemberFunction() {
	Point p;
	p.x = p.y = 10;
}

// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern stfld int32 class Point::y
void ChainedAssignmentMemberFunction() {
	Point p1, p2;
	p1.x = p2.x = 5;
	p1.y = p2.y = 10;
}

// Member access with pointers (arrow operator)
// emit_il:pattern ldfld int32 class Point::x
int PointerMemberAccessFunction() {
	Point p;
	p.x = 42;
	Point* ptr = &p;
	return ptr->x;
}

// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern add
int PointerMemberAccessFunction2() {
	Point p;
	p.x = 10;
	p.y = 20;
	Point* ptr = &p;
	ptr->x = 15;
	ptr->y = 25;
	return ptr->x + ptr->y;
}

// Chained pointer member access
// emit_il:pattern ldfld class Node class Node::next
// emit_il:pattern ldfld int32 class Node::data
int ChainedPointerAccessFunction() {
	Node n1, n2;
	n1.data = 100;
	n2.data = 200;
	n1.next = &n2;
	n2.next = NULL;
	return n1.next->data;
}

// emit_il:pattern ldfld class Node class Node::next
// emit_il:pattern ldfld class Node class Node::next
// emit_il:pattern ldfld int32 class Node::data
int ChainedPointerAccessFunction2() {
	Node n1, n2, n3;
	n1.data = 1;
	n2.data = 2;
	n3.data = 3;
	n1.next = &n2;
	n2.next = &n3;
	n3.next = NULL;
	return n1.next->next->data;
}

// Mixed dot and arrow access
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern add
int MixedAccessFunction() {
	Rectangle r;
	Rectangle* ptr = &r;
	ptr->topLeft.x = 5;
	ptr->topLeft.y = 10;
	return ptr->topLeft.x + r.topLeft.y;
}

// Member access in loops
// emit_il:pattern ldfld int32 class Container::count
// emit_il:pattern stelem.i4
// emit_il:pattern ldelem.i4
int MemberAccessInLoopFunction() {
	Container c;
	int sum = 0;
	c.count = 10;
	for (int i = 0; i < c.count; i++) {
		c.values[i] = i;
		sum += c.values[i];
	}
	return sum;
}

// Sizeof on struct members
// emit_il:pattern ldc.i4 0x4
int SizeofMemberFunction() {
	Point p;
	int size_x = sizeof(p.x);
	int size_y = sizeof(p.y);
	return size_x + size_y;
}

// Address of member
// emit_il:expect-fallback
int AddressOfMemberFunction() {
	Point p;
	p.x = 42;
	int* ptr = &p.x;
	*ptr = 100;
	return p.x;
}

// Member access with typedef'd structs
typedef struct {
	int a;
	int b;
} Anonymous;

// emit_il:pattern stfld int32 class Anonymous::a
// emit_il:pattern stfld int32 class Anonymous::b
// emit_il:pattern add
int AnonymousStructMemberFunction() {
	Anonymous s;
	s.a = 10;
	s.b = 20;
	return s.a + s.b;
}

// Union member access
typedef union Data {
	int i;
	float f;
	char c;
} Data;

// emit_il:pattern stfld int32 class Data::i
// emit_il:pattern ldfld int32 class Data::i
int UnionMemberAccessFunction() {
	Data d;
	d.i = 42;
	return d.i;
}

// emit_il:pattern stfld float32 class Data::f
// emit_il:pattern stfld int32 class Data::i
// emit_il:pattern ldfld int32 class Data::i
int UnionMemberAccessFunction2() {
	Data d;
	d.f = 3.14f;
	d.i = 100;
	return d.i;
}

// Member access in return statement
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
Point ReturnStructFunction() {
	Point p;
	p.x = 1;
	p.y = 2;
	return p;
}

// emit_il:pattern call class Point Global::ReturnStructFunction()
// emit_il:pattern ldfld int32 class Point::x
// emit_il:pattern ldfld int32 class Point::y
// emit_il:pattern add
int AccessReturnedStructFunction() {
	Point p = ReturnStructFunction();
	return p.x + p.y;
}

// Compound member operations
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern add
// emit_il:pattern mul
int CompoundMemberOperationFunction() {
	Point p;
	p.x = 10;
	p.x += 5;
	p.x *= 2;
	return p.x;
}

// Member comparison
// emit_il:pattern ceq
// emit_il:pattern and
int MemberComparisonFunction() {
	Point p1, p2;
	p1.x = 10;
	p1.y = 20;
	p2.x = 10;
	p2.y = 15;
	if (p1.x == p2.x && p1.y != p2.y) {
		return 1;
	}
	return 0;
}

// Compound assignment through nested members (value type chain)
// emit_il:pattern dup
// emit_il:pattern ldfld int32 class Stats::hits
// emit_il:pattern add
// emit_il:pattern stfld int32 class Stats::hits
int NestedCompoundValueType() {
	Tracker t = {0};
	t.stats.hits = 10;
	t.stats.hits += 5;
	t.stats.misses += 3;
	return t.stats.hits + t.stats.misses;
}

// Compound assignment through pointer member chain
// emit_il:pattern dup
// emit_il:pattern ldfld int32 class Stats::hits
// emit_il:pattern stfld int32 class Stats::hits
int NestedCompoundPointerChain(Tracker* tr) {
	tr->stats.hits += 7;
	tr->stats.misses -= 2;
	return tr->stats.hits + tr->stats.misses;
}

// Compound assignment with all arithmetic operators
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
int CompoundAssignmentVariety() {
	Rectangle r = {0};
	r.topLeft.x = 100;
	r.topLeft.y = 200;
	r.topLeft.x -= 10;
	r.topLeft.y *= 2;
	r.bottomRight.x |= 0xFF;
	r.bottomRight.y &= 0x0F;
	return r.topLeft.x + r.topLeft.y + r.bottomRight.x + r.bottomRight.y;
}
