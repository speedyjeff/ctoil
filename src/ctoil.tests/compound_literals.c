#include <stdlib.h>

// emit_il:file validate

// Compound literal for struct
typedef struct Point {
	int x;
	int y;
} Point;

// Compound literal as function argument
int SumArray(int* arr, int size) {
	int sum = 0;
	for (int i = 0; i < size; i++) {
		sum += arr[i];
	}
	return sum;
}

// emit_il:pattern call class Point Global::ReturnCompoundLiteralFunction()
// emit_il:pattern ldfld int32 class Point::x
// emit_il:pattern ldfld int32 class Point::y
// emit_il:pattern add
int UseReturnedCompoundLiteralFunction() {
	Point* p = ReturnCompoundLiteralFunction();
	return p->x + p->y;
}

// Nested compound literals
typedef struct Rectangle {
	Point topLeft;
	Point bottomRight;
} Rectangle;

typedef int IntArray[5];

// emit_il:pattern newobj instance void class Point::.ctor()
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern add
int CompoundLiteralStructFunction() {
	Point p = (Point){10, 20};
	return p.x + p.y;
}

// emit_il:pattern newobj instance void class Point::.ctor()
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern add
int CompoundLiteralStructFunction2() {
	Point* p = &(Point){5, 15};
	return p->x + p->y;
}

// emit_il:expect-fallback
int CompoundLiteralArrayFunction() {
	int* arr = (int[]){1, 2, 3, 4, 5};
	return arr[2];
}

// emit_il:skip
int CompoundLiteralArrayFunction2() {
	int sum = 0;
	for (int i = 0; i < 3; i++) {
		sum += ((int[]){10, 20, 30})[i];
	}
	return sum;
}

// emit_il:skip
int CompoundLiteralArgumentFunction() {
	return SumArray((int[]){1, 2, 3, 4}, 4);
}

// emit_il:expect-fallback
int CompoundLiteralLvalueFunction() {
	(Point){0, 0}.x = 100;
	Point p = (Point){0, 0};
	p.x = 50;
	return p.x;
}

// emit_il:pattern newobj instance void class Point::.ctor()
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
Point* ReturnCompoundLiteralFunction() {
	return &(Point){42, 84};
}

// emit_il:pattern stfld class Point class Rectangle::bottomRight
// emit_il:pattern ldfld int32 class Point::x
int NestedCompoundLiteralFunction() {
	Rectangle r = (Rectangle){
		(Point){0, 0},
		(Point){100, 100}
	};
	return r.bottomRight.x;
}

// emit_il:pattern stfld int32 class Point::y
int CompoundLiteralDesignatedFunction() {
	Point p = (Point){.x = 10, .y = 20};
	return p.y;
}

// emit_il:expect-fallback
int CompoundLiteralSizedArrayFunction() {
	int* arr = (int[5]){1, 2, 3};
	return arr[4];
}

// emit_il:pattern brfalse
// emit_il:pattern stfld int32 class Point::x
int CompoundLiteralConditionalFunction(int choice) {
	Point p = choice ? (Point){1, 2} : (Point){3, 4};
	return p.x;
}

// emit_il:skip
int* CompoundLiteralLifetimeFunction() {
	int* ptr = &(int){100};
	return ptr;
}

// emit_il:expect-fallback
int CompoundLiteral2DArrayFunction() {
	int (*arr)[3] = (int[][3]){{1, 2, 3}, {4, 5, 6}};
	return arr[1][2];
}

// emit_il:expect-fallback
int CompoundLiteralTypedefFunction() {
	IntArray* arr = &(IntArray){1, 2, 3, 4, 5};
	return (*arr)[3];
}

// emit_il:pattern brfalse
// emit_il:pattern newobj instance void class Point::.ctor()
// emit_il:pattern stfld int32 class Point::x
// emit_il:pattern stfld int32 class Point::y
// emit_il:pattern add
int CompoundLiteralLoopFunction() {
	int sum = 0;
	for (int i = 0; i < 5; i++) {
		Point p = (Point){i, i * 2};
		sum += p.x + p.y;
	}
	return sum;
}
