#include <stdlib.h>

// emit_il:file validate

// Designated initializers for structs
typedef struct Person {
	char* name;
	int age;
	float height;
} Person;

// Nested struct/array initialization
typedef struct Address {
	char* street;
	char* city;
	int zip;
} Address;

typedef struct Employee {
	Person person;
	Address address;
	int id;
} Employee;

// Union initialization
typedef union Data {
	int i;
	float f;
	char* s;
} Data;

// Struct with array member initialization
typedef struct Container {
	int values[5];
	int count;
} Container;

// emit_il:pattern newarr int32
// emit_il:pattern stelem.i4
void PartialInitFunction2() {
	int arr[5] = {0};
	int arr2[10] = {1};
}

// emit_il:pattern newarr class Person
// emit_il:pattern newobj instance void class Person::.ctor()
// emit_il:pattern stfld string class Person::name
// emit_il:pattern stelem.ref
void ArrayOfStructsInitFunction2() {
	Person people[] = {
		{"Dave", 28, 5.8},
		{"Eve", 26, 5.5}
	};
}

// emit_il:expect-fallback
void UnionInitFunction2() {
	Data d = {100};
}

// Nested array initialization
// emit_il:expect-fallback
void NestedArrayInitFunction() {
	int arr[3][3] = {
		{1, 2, 3},
		{4, 5, 6},
		{7, 8, 9}
	};
}

// String initialization
// emit_il:expect-fallback
void StringInitFunction() {
	char str1[] = "Hello";
	char str2[10] = "Hi";
	char str3[] = {'H', 'i', '\0'};
}

// Zero initialization
// emit_il:pattern stloc p
void ZeroInitFunction() {
	int arr[100] = {0};
	Person p = {0};
}

// emit_il:expect-fallback
void StructArrayMemberInitFunction2() {
	Container c = {
		{10, 20, 30},
		3
	};
}

// Nested anonymous struct initialization
typedef struct NestedAnonymousStruct {
	struct {
		int x;
		int y;
	};
	int z;
} NestedAnonymousStruct;

// emit_il:pattern stfld int32 class NestedAnonymousStruct::x
// emit_il:pattern stfld int32 class NestedAnonymousStruct::z
void NestedAnonymousFunction() {
	NestedAnonymousStruct s;
	s.x = 10;
	s.y = 20;
	s.z = 30;
}

// Anonymous union in struct
typedef struct StructWithAnonUnion {
	int type;
	union {
		int i;
		float f;
		char* s;
	};
} StructWithAnonUnion;

// emit_il:pattern stfld int32 class StructWithAnonUnion::i
void AnonUnionFunction() {
	StructWithAnonUnion s;
	s.type = 1;
	s.i = 42;
}

// Struct assignment
typedef struct AssignableStruct {
	int a;
	int b;
	int c;
} AssignableStruct;

// emit_il:pattern stfld int32 class AssignableStruct::c
// emit_il:pattern stloc s2
void StructAssignmentFunction() {
	AssignableStruct s1 = {1, 2, 3};
	AssignableStruct s2;
	s2 = s1;
}

// Struct initialization with nested designated initializers
typedef struct NestedDesignatedStruct {
	struct {
		int x;
		int y;
	} point;
	int value;
} NestedDesignatedStruct;

// emit_il:expect-fallback
void DesignatedArrayFunction() {
	int arr[10] = {[0] = 1, [5] = 2, [9] = 3};
	int arr2[5] = {[2] = 10, [4] = 20};
}

// emit_il:expect-fallback
void DesignatedArrayFunction2() {
	int arr[] = {[0] = 1, [3] = 4, [5] = 6};
}

// emit_il:pattern newobj instance void class Person::.ctor()
// emit_il:pattern stfld string class Person::name
// emit_il:pattern stfld float32 class Person::height
void DesignatedStructFunction() {
	Person p = {.name = "John", .age = 30, .height = 5.9};
	Person p2 = {.age = 25, .name = "Jane"};
}

// emit_il:pattern stfld int32 class Person::age
void DesignatedStructFunction2() {
	Person p = {
		.name = "Alice",
		.age = 28
	};
}

// emit_il:pattern stelem.i4
// emit_il:pattern stfld int32 class Person::age
void PartialInitFunction() {
	int arr[10] = {1, 2, 3};
	Person p = {.age = 20};
}

// emit_il:pattern stfld class Person class Employee::person
// emit_il:pattern stfld class Address class Employee::address
// emit_il:pattern stfld int32 class Employee::id
void NestedStructInitFunction() {
	Employee e = {
		.person = {.name = "Bob", .age = 35, .height = 6.0},
		.address = {.street = "Main St", .city = "NYC", .zip = 10001},
		.id = 12345
	};
}

// emit_il:pattern stfld string class Address::city
void NestedStructInitFunction2() {
	Employee e = {
		{.name = "Carol", .age = 40},
		{.city = "LA"},
		99999
	};
}

// emit_il:pattern newarr class Person
// emit_il:pattern newobj instance void class Person::.ctor()
// emit_il:pattern stfld string class Person::name
// emit_il:pattern stelem.ref
void ArrayOfStructsInitFunction() {
	Person people[3] = {
		{.name = "Alice", .age = 25},
		{.name = "Bob", .age = 30},
		{.name = "Carol", .age = 35}
	};
}

// emit_il:expect-fallback
void UnionInitFunction() {
	Data d = {.i = 42};
	Data d2 = {.f = 3.14};
	Data d3 = {.s = "hello"};
}

int g_static_arr[5] = {1, 2, 3, 4, 5};
Person g_static_person = {.name = "Global", .age = 0};

// emit_il:pattern ldstr "Static"
// emit_il:pattern stfld int32 class Person::age
void StaticInitFunction() {
	static int s_arr[3] = {10, 20, 30};
	static Person s_person = {.name = "Static", .age = 50};
}

// emit_il:pattern ldstr "Auto"
void AutoInitFunction() {
	int arr[3] = {1, 2, 3};
	Person p = {.name = "Auto", .age = 25};
}

// emit_il:expect-fallback
void MixedInitFunction() {
	int arr[10] = {1, 2, [5] = 6, 7, 8};
	Person p = {"Name", .age = 30, 5.9};
}

// emit_il:expect-fallback
void NestedArrayInitFunction2() {
	int arr[2][3] = {
		[0] = {1, 2, 3},
		[1] = {[2] = 6}
	};
}

// emit_il:expect-fallback
void DesignatedCalcFunction() {
	int arr[10] = {[sizeof(int)] = 100};
}

// emit_il:expect-fallback
void StructArrayMemberInitFunction() {
	Container c = {
		.values = {1, 2, 3, 4, 5},
		.count = 5
	};
}

// emit_il:expect-fallback
void NestedDesignatedInitFunction() {
	NestedDesignatedStruct s = {
		.point = {.x = 10, .y = 20},
		.value = 30
	};
}


