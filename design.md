# `ctoil` Design — C to IL Translation

This document describes how `ctoil` translates C source code into verifiable MSIL
(Microsoft Intermediate Language). Each section shows the C input, the IL output,
and any caveats. The final section covers C patterns that **cannot** be translated
and explains why.

---

## 1. Scalar Type Mapping

C types map to fixed-size IL primitives.

| C Type | IL Type | Notes |
|---|---|---|
| `int` | `int32` | Always 32-bit |
| `unsigned int` | `int32` | Sign handled at instruction level (`div.un`, `cgt.un`) |
| `short` | `int16` | |
| `long` / `long long` | `int64` | |
| `size_t` | `uint64` | 64-bit unsigned |
| `char` | `char` (IL `char` / `int32`) | Single byte, used in char arrays |
| `float` | `float32` | |
| `double` | `float64` | |
| `_Bool` / `bool` | `int32` | 0 or 1 |
| `void` | `void` | Return type only |

```c
int add(int a, int b) {
    int sum = a + b;
    return sum;
}
```

```il
.method public hidebysig static int32 add(int32 a, int32 b) cil managed {
    .maxstack 64
    .locals init (int32 sum)
    ldarg a
    ldarg b
    add
    stloc sum
    ldloc sum
    ret
}
```

---

## 2. Pointer Type Mapping

Pointer types receive fundamentally different treatment depending on the base type.

| C Type | IL Type | Rationale |
|---|---|---|
| `int*`, `short*`, `long*` | `native int` | Opaque pointer — no managed indexing |
| `const char*` | `string` | Immutable managed string |
| `char*` (parameter, non-const) | `char[]` | Mutable buffer — caller sees changes |
| `char*` (local variable) | `string` | Immutable; use `char buf[N]` for mutation |
| `void*` | `object` | Generic managed reference |
| `void**` | `object[]` | Array of generic references |
| `struct X*` | `class X` | Managed class reference |
| `int[]` | `int32[]` | Managed array |

```c
typedef struct {
    int x;
    int y;
} Point;

void example(const char* name, Point* p, void* data) { }
```

```il
.method public hidebysig static void example(
    string name, class Point p, object data) cil managed { ... }
```

---

## 3. Struct and Enum Translation

### Structs become classes

Every C struct becomes an IL class extending `System.Object`, with a generated
constructor that initializes array fields.

```c
typedef struct {
    int a;
    float b;
    float c[2];
} first_struct;
```

```il
.class public ansi beforefieldinit first_struct extends [mscorlib]System.Object {
  .field public int32 a
  .field public float32 b
  .field public float32[] c

  .method public hidebysig specialname rtspecialname instance void .ctor() cil managed {
    .maxstack 64
    .locals init (int32 V_0)
    ldarg.0
    call instance void [mscorlib]System.Object::.ctor()
    // initialize array field c
    ldarg.0
    ldc.i4 0x2
    newarr float32
    stfld float32[] class first_struct::c
    ret
  }
}
```

### Enums extend System.Enum

```c
typedef enum { RED, GREEN, BLUE } color;
```

```il
.class public auto ansi sealed color extends [mscorlib]System.Enum {
  .field public specialname rtspecialname int32 value__
  .field public static literal int32 RED = int32(0x0)
  .field public static literal int32 GREEN = int32(0x1)
  .field public static literal int32 BLUE = int32(0x2)
}
```

### IL keyword escaping

Field or type names that collide with IL keywords are single-quoted:

```c
typedef struct { int value; int type; } token;
```

```il
.field public int32 'value'
.field public int32 'type'
```

Reserved words: `value`, `type`, `this`, `base`, `object`, `method`, `ret`,
`error`, `array`, `struct`, and others.

---

## 4. Memory Management — malloc / free

`malloc` is an emitter intrinsic. When the destination type is known at the call
site, the emitter replaces malloc with the appropriate managed allocation.

### Struct allocation

```c
Point* p = (Point*)malloc(sizeof(Point));
p->x = 1;
p->y = 2;
free(p);
```

```il
// malloc(sizeof(Point)) → newobj
ldc.i4 0x8
pop
newobj instance void class Point::.ctor()
stloc p

// p->x = 1
ldloc p
ldc.i4 0x1
stfld int32 class Point::x

// p->y = 2
ldloc p
ldc.i4 0x2
stfld int32 class Point::y

// free(p) → no-op (garbage collected)
```

### String buffer allocation

```c
char* buf = (char*)malloc(256);
```

```il
// malloc for char* → empty string (immutable managed string)
ldc.i4 0x100
pop
ldstr ""
stloc buf
```

### Untyped void* allocation

```c
void* data = malloc(100);
```

```il
// void* malloc → newobj object
ldc.i4 0x64
pop
newobj instance void object::.ctor()
stloc data
```

`free()` and `realloc()` are no-ops in IL — the GC manages lifetime.

---

## 5. String Handling

C string literals (`const char*`) become managed `string` values. Non-const `char*`
function parameters become `char[]` (mutable, null-terminated managed arrays), providing
C-like pass-by-pointer semantics for buffer parameters.

| Declaration | IL Type | Semantics |
|---|---|---|
| `const char* p` (param) | `string` | Immutable, read-only |
| `char* p` (param, non-const) | `char[]` | Mutable, caller sees changes |
| `char* p` (local) | `string` | Immutable (use `char buf[N]` for mutation) |
| `char buf[N]` (local) | `char[]` | Mutable, fixed-size array |

**Call-site conversions** (inserted automatically):
- `string` → `char[]` param: calls `PALIL::string_to_char_buffer(string)` (null-terminated copy)
- `char[]` → `string` param: calls `PALIL::char_buffer_to_string(char[])` (reads until `\0`)

### Literals and concatenation

```c
const char* str = "Hello, " "World!";
```

```il
ldstr "Hello, "
ldstr "World!"
call string [mscorlib]System.String::Concat(string, string)
stloc str
```

### Character dereference (`*cursor`)

Dereferencing a `const char*` reads the first character of the managed string.
The emitter generates a null-check and bounds-check sequence:

```c
char ch = *text;
```

```il
ldarg text
dup
brtrue string_non_null_X
pop
ldc.i4.0
br string_char_end_Y
string_non_null_X:
dup
call instance int32 [mscorlib]System.String::get_Length()
ldc.i4.0
cgt
brtrue string_has_char_Z
pop
ldc.i4.0
br string_char_end_Y
string_has_char_Z:
ldc.i4.0
call instance char [mscorlib]System.String::get_Chars(int32)
string_char_end_Y:
stloc ch
```

### Pointer advancement (`cursor++` on strings)

Incrementing a `const char*` is translated to `Substring(1)`:

```c
const char* cursor = text;
while (*cursor != '\0') {
    cursor++;
}
```

```il
// cursor++ on a string
ldloc cursor
ldc.i4.1
call instance string [mscorlib]System.String::Substring(int32)
stloc cursor
```

### Pointer subtraction (string span length)

```c
int length = (int)(end - start);
```

When both operands are `string`, the emitter calls `get_Length()` on each and
subtracts, giving the character count difference:

```il
ldloc end
call instance int32 [mscorlib]System.String::get_Length()
ldloc start
call instance int32 [mscorlib]System.String::get_Length()
sub
```

### PAL string functions

Standard library string functions dispatch to the PAL:

```c
size_t len = strlen(text);
int cmp = strcmp(a, b);
const char* found = strchr(text, 'x');
```

```il
ldarg text
call uint64 PALIL::strlen(string)
stloc len

ldarg a
ldarg b
call int32 PALIL::strcmp(string, string)
stloc cmp

ldarg text
ldc.i4 0x78
call string PALIL::strchr(string, int32)
stloc found
```

---

## 6. Control Flow

### if / else

```c
if (a > 0) {
    return 1;
} else {
    return 0;
}
```

```il
ldarg a
ldc.i4 0x0
cgt
brfalse if_false_X
// true branch
ldc.i4 0x1
ret
br if_end_Y
if_false_X:
// false branch
ldc.i4 0x0
ret
if_end_Y:
```

### while loop

```c
int i = 0;
while (i < 10) {
    i++;
}
```

```il
ldc.i4 0x0
stloc i
while_start_X:
ldloc i
ldc.i4 0xA
clt
brfalse while_end_Y
// body — i++
ldloc i
ldc.i4.1
add
stloc i
br while_start_X
while_end_Y:
```

### for loop

```c
for (int i = 0; i < 10; i++) {
    // body
}
```

The for loop is decomposed into: initializer, condition check, body, increment,
and branch back.

```il
ldc.i4 0x0
stloc i
for_start_X:
ldloc i
ldc.i4 0xA
clt
brfalse for_end_Y
// body
br for_inc_Z
for_inc_Z:
// i++
ldloc i
ldc.i4.1
add
stloc i
br for_start_X
for_end_Y:
```

### do-while loop

```c
do {
    i++;
} while (i < 10);
```

```il
dowhile_start_X:
// body — i++
ldloc i
ldc.i4.1
add
stloc i
// condition
ldloc i
ldc.i4 0xA
clt
brtrue dowhile_start_X
```

### switch / case

Switch statements are lowered into chained if/else comparisons:

```c
switch (a) {
    case 1: return 1;
    case 2: return 2;
    default: return 0;
}
```

```il
ldarg a
ldc.i4 0x1
ceq
brfalse if_false_X
ldc.i4 0x1
ret
if_false_X:
ldarg a
ldc.i4 0x2
ceq
brfalse if_false_Y
ldc.i4 0x2
ret
if_false_Y:
// default
ldc.i4 0x0
ret
```

### goto

C labels become IL labels directly:

```c
int i = 0;
start:
    i++;
    if (i < 10) goto start;
```

```il
ldc.i4 0x0
stloc i
start:
ldloc i
ldc.i4.1
add
stloc i
ldloc i
ldc.i4 0xA
clt
brfalse if_false_X
br start
if_false_X:
```

---

## 7. Function Calls and the PAL

### Direct calls

C functions declared in the same translation unit become static methods in the
`Global` class:

```c
int helper(int x) { return x + 1; }
int caller() { return helper(42); }
```

```il
.method public hidebysig static int32 caller() cil managed {
    ldc.i4 0x2A
    call int32 Global::helper(int32)
    ret
}
```

### PAL dispatch

Functions not defined in the translation unit (standard library, Win32, etc.)
are resolved against the PAL file (`il_pal.il`). The emitter reads the PAL
method signatures at startup to determine parameter and return types.

```c
FILE* fp = fopen("data.txt", "rb");
int ch = fgetc(fp);
fclose(fp);
```

```il
ldstr "data.txt"
ldstr "rb"
call class FILE PALIL::fopen(string, string)
stloc fp

ldloc fp
call int32 PALIL::fgetc(class FILE)
stloc ch

ldloc fp
call int32 PALIL::fclose(class FILE)
pop
```

The PAL provides managed implementations for: `strlen`, `strcmp`, `strncmp`,
`strchr`, `strrchr`, `strstr`, `strcpy_s`, `strcat_s`, `sprintf_s`, `printf`,
`fprintf`, `fopen`, `fclose`, `fgetc`, `fseek`, `ftell`, `fread`, `fflush`,
`fwrite`, `fputs`, `isspace`, `isalpha`, `isdigit`, `isalnum`, `tolower`,
`atoi`, `exit`, `memset`, `abs`, and Win32 APIs like `GetFileAttributesA`,
`GetTempPathA`, `GetTempFileNameA`, `DeleteFileA`.

---

## 8. Variadic Functions (va_args)

C variadic arguments are packed into a managed `object[]` array.

### Declaration

```c
int SumVariadic(int count, ...) {
    va_list args;
    va_start(args, count);
    int total = 0;
    for (int i = 0; i < count; i++) {
        total += va_arg(args, int);
    }
    va_end(args);
    return total;
}
```

```il
// The ... parameter becomes object[] __ctoil_varargs
.method public hidebysig static int32 SumVariadic(
    int32 count, object[] __ctoil_varargs) cil managed {
    .locals init (class CToilVarArgs args, int32 total, int32 i)

    // va_start → wrap the object[] in a CToilVarArgs helper
    newobj instance void CToilVarArgs::.ctor()
    dup
    ldarg __ctoil_varargs
    stfld object[] class CToilVarArgs::values
    dup
    ldc.i4.0
    stfld int32 class CToilVarArgs::index
    stloc args

    // va_arg → unbox from the managed array
    ldloc args
    ldfld object[] class CToilVarArgs::values
    ldloc args
    dup
    ldfld int32 class CToilVarArgs::index
    dup
    ldc.i4.1
    add
    stfld int32 class CToilVarArgs::index    // index++
    ldelem.ref
    unbox.any int32                          // unbox to int
    ...
}
```

### Call site

```c
int result = SumVariadic(3, 10, 20, 30);
```

```il
// fixed argument
ldc.i4 0x3
// pack trailing arguments into object[]
ldc.i4 3
newarr object
dup
ldc.i4 0
ldc.i4 0xA
box int32
stelem.ref
dup
ldc.i4 1
ldc.i4 0x14
box int32
stelem.ref
dup
ldc.i4 2
ldc.i4 0x1E
box int32
stelem.ref
call int32 Global::SumVariadic(int32, object[])
```

---

## 9. Operators

### Arithmetic

| C | IL |
|---|---|
| `a + b` | `add` |
| `a - b` | `sub` |
| `a * b` | `mul` |
| `a / b` | `div` |
| `a % b` | `rem` |
| `-a` | `neg` |

### Comparison

| C | IL |
|---|---|
| `a == b` | `ceq` |
| `a != b` | `ceq` then `ldc.i4.0; ceq` (invert) |
| `a < b` | `clt` |
| `a > b` | `cgt` |
| `a <= b` | `cgt` then `ldc.i4.0; ceq` (invert) |
| `a >= b` | `clt` then `ldc.i4.0; ceq` (invert) |

### Bitwise

| C | IL |
|---|---|
| `a & b` | `and` |
| `a \| b` | `or` |
| `a ^ b` | `xor` |
| `~a` | `not` |
| `a << b` | `shl` |
| `a >> b` | `shr` |

### Logical (short-circuit)

`&&` and `||` use branching for short-circuit evaluation:

```c
if (a > 0 && b > 0) { ... }
```

```il
ldloc a
ldc.i4 0x0
cgt
brfalse logical_false_X    // short-circuit: skip b if a is false
ldloc b
ldc.i4 0x0
cgt
brtrue logical_true_Y
logical_false_X:
ldc.i4.0
br logical_end_Z
logical_true_Y:
ldc.i4.1
logical_end_Z:
brfalse if_false_W
```

### Compound assignment

```c
x += 5;
```

```il
ldloc x
ldc.i4 0x5
add
dup
box int32
stloc __ctoil_assign_tmp    // preserve assignment value
stloc x
ldloc __ctoil_assign_tmp
unbox.any int32
pop                          // discard statement result
```

The `__ctoil_assign_tmp` pattern preserves the C semantics that assignment
expressions produce a value.

### Increment / Decrement

```c
i++;   // post-increment
++i;   // pre-increment
```

Post-increment loads the original value first, then stores the incremented value.
Pre-increment stores first, then the new value is the expression result.

### sizeof

`sizeof` is resolved at compile time to a constant:

```c
size_t s = sizeof(Point);
```

```il
ldc.i4 0x8
conv.u8
stloc s
```

### Ternary operator

```c
int max = (a > b) ? a : b;
```

```il
ldarg a
ldarg b
cgt
brfalse ternary_false_X
ldarg a
br ternary_end_Y
ternary_false_X:
ldarg b
ternary_end_Y:
stloc max
```

### Comma operator

```c
int x = (a++, b);
```

```il
// evaluate left side (a++) for side effect
ldloc a
dup
ldc.i4.1
add
stloc a
pop                  // discard a's value
// right side is the expression result
ldloc b
stloc x
```

---

## 10. Member Access

### Direct field access (`.`)

```c
Point p;
p.x = 10;
int val = p.x + p.y;
```

```il
// p.x = 10
ldloc p
ldc.i4 0xA
stfld int32 class Point::x

// p.x + p.y
ldloc p
ldfld int32 class Point::x
ldloc p
ldfld int32 class Point::y
add
```

### Arrow operator (`->`)

Since struct pointers are class references, `->` uses the same `ldfld`/`stfld`
as `.` — no indirection difference in IL:

```c
Point* p = get_point();
int val = p->x;
```

```il
call class Point Global::get_point()
stloc p
ldloc p
ldfld int32 class Point::x
stloc val
```

### Chained member access

```c
int w = r.topLeft.x;
```

```il
ldloc r
ldfld class Point class Rectangle::topLeft
ldfld int32 class Point::x
stloc w
```

### Array fields

```c
c.values[0] = 42;
int v = c.values[1];
```

```il
// c.values[0] = 42
ldloc c
ldfld int32[] class Container::values
ldc.i4.0
ldc.i4 0x2A
stelem.i4

// v = c.values[1]
ldloc c
ldfld int32[] class Container::values
ldc.i4.1
ldelem.i4
stloc v
```

---

## 11. Array Handling

### Declaration and initialization

```c
int arr[5] = { 1, 2, 3, 4, 5 };
```

```il
ldc.i4 0x5
newarr int32
// store element 0
dup
ldc.i4.0
ldc.i4 0x1
stelem.i4
// store element 1
dup
ldc.i4.1
ldc.i4 0x2
stelem.i4
// ... repeats for each element
stloc arr
```

### Indexing

```c
int val = arr[2];
arr[3] = 99;
```

```il
ldloc arr
ldc.i4 0x2
ldelem.i4
stloc val

ldloc arr
ldc.i4 0x3
ldc.i4 0x63
stelem.i4
```

### Array of structs

```c
Person people[2] = { {"Alice", 30}, {"Bob", 25} };
```

```il
ldc.i4 0x2
newarr class Person
// element 0
dup
ldc.i4.0
newobj instance void class Person::.ctor()
dup
ldstr "Alice"
stfld string class Person::name
dup
ldc.i4 0x1E
stfld int32 class Person::age
stelem.ref
// element 1
dup
ldc.i4.1
newobj instance void class Person::.ctor()
dup
ldstr "Bob"
stfld string class Person::name
dup
ldc.i4 0x19
stfld int32 class Person::age
stelem.ref
stloc people
```

---

## 12. Compound Literals

### Struct compound literal

```c
Point p = (Point){ 10, 20 };
```

```il
newobj instance void class Point::.ctor()
dup
ldc.i4 0xA
stfld int32 class Point::x
dup
ldc.i4 0x14
stfld int32 class Point::y
stloc p
```

### Designated initializers

```c
Point p = (Point){ .y = 20, .x = 10 };
```

Fields are stored in their designated positions — the order in the initializer
list does not affect the IL field stores.

### Nested compound literals

```c
Rectangle r = (Rectangle){ (Point){0, 0}, (Point){100, 100} };
```

Inner `Point` literals are emitted as inline `newobj` + field stores, then stored
into the outer `Rectangle` fields.

---

## 13. void* and object Coercion

`void*` maps to `object` in IL. When a `void*` value (from `list_get`, etc.) is
stored into a typed variable, the emitter inserts a `castclass` instruction.

### The list_get pattern

```c
il_typeinfo* info = (il_typeinfo*)list_get(collection, i);
```

```il
// list_get returns object (the managed void*)
ldarg collection
ldloc i
call object Global::list_get(class list_struct, int32)
// coerce object → specific class via castclass
castclass class il_typeinfo
stloc info
```

This pattern enables generic containers in C to work with the managed type system.
The `castclass` is emitted automatically when `type_is_store_compatible` detects
an `object` value being stored into a specific class variable.

---

## 14. Cast Translation

### Numeric conversions

```c
int i = (int)3.14;         // conv.i4
double d = (double)42;     // conv.r8
unsigned u = (unsigned)x;  // conv.u4
float f = (float)i;        // conv.r4
```

### Managed reference casts

```c
char* s = (char*)obj;      // castclass string
Point* p = (Point*)data;   // castclass class Point
```

```il
ldloc obj
castclass [mscorlib]System.String
stloc s

ldloc data
castclass class Point
stloc p
```

### Object to native int (rejected)

Casting from a managed reference (`object`) to `native int` (e.g., `(int*)data`)
is not verifiable in IL. The emitter detects this and falls back to the C emitter.

---

## 15. Global and Static Variables

### File-scope globals

```c
int global_counter = 0;

void increment() {
    global_counter++;
}
```

```il
.field public static int32 global_counter

.method public hidebysig specialname rtspecialname static void .cctor() cil managed {
    ldc.i4 0x0
    stsfld int32 Global::global_counter
    ret
}

.method public hidebysig static void increment() cil managed {
    ldsfld int32 Global::global_counter
    ldc.i4.1
    add
    stsfld int32 Global::global_counter
    ret
}
```

### const

```c
const int MAX = 100;
```

```il
.field public static initonly int32 MAX
```

---

## 16. Self-Compile

`ctoil` can compile all 14 of its own source files to IL:

```
src\ctoil\list.c               src\ctoil\main.c
src\ctoil\partial_declaration.c src\ctoil\malloc_tracked.c
src\ctoil\ast.c                 src\ctoil\preprocessor.c
src\ctoil\ctio.c                src\ctoil\semanticizer.c
src\ctoil\standard_lib.c        src\ctoil\tokenizer.c
src\ctoil\expressions.c         src\ctoil\emit\c\emit_c.c
src\ctoil\emit\il\emit_il.c     src\ctoil\emit\il\il_typeinfo.c
```

Key patterns exercised by the self-compile:

- **Generic containers** — `list_get()` returns `void*` → `object`, cast to
  specific struct types via `castclass`
- **Recursive struct trees** — AST nodes with self-referential pointers
- **String-heavy processing** — tokenizer walks `const char*` buffers using
  pointer arithmetic translated to `Substring`
- **malloc / free** — memory allocation for AST nodes, token lists, type info
  structs all translated to `newobj`
- **Large switch tables** — the emitter itself uses extensive switch/case logic
  lowered to chained if/else

---

## 17. C Patterns That Do NOT Translate to IL

The following C patterns cause the emitter to fall back to the C emitter. These
represent fundamental mismatches between C's memory model and IL's verifiable
managed type system.

### Array decay to pointer

```c
void ArrayDecayBasic() {
    int arr[10];
    int* ptr = arr;    // array name decays to pointer
    ptr[0] = 42;
}
```

**Why it fails**: IL arrays (`int32[]`) and native pointers (`native int`) are
distinct types. There is no verifiable way to convert a managed array reference
to a raw pointer. Array indexing via `ldelem` / `stelem` works, but assigning the
array itself to a `native int` local is not type-safe.

### Mutable string / char buffer writes

```c
void MutableString() {
    char text[] = "Hello";
    text[0] = 'X';            // writes to a character
}
```

**Why it fails**: C string literals map to `System.String`, which is immutable in .NET.
For local `char*` variables, mutation requires using a `char buf[N]` array instead.
However, non-const `char*` **function parameters** are now emitted as `char[]`
(mutable managed array), so callers passing a buffer see modifications correctly.

### Pointer arithmetic on non-string types

```c
void PointerArithmetic() {
    int arr[5] = {1, 2, 3, 4, 5};
    int* p = arr;
    p++;                       // advance pointer
    int val = *p;              // dereference
}
```

**Why it fails**: `native int` has no concept of what it points to or the element
stride. `p++` on a `native int` would need to know the element size (4 bytes for
int) and the backing storage — information not available in verifiable IL. String
pointer advancement works because it maps to `Substring(1)`.

### Multi-level pointer indirection

```c
void DoublePointer() {
    int a = 42;
    int* b = &a;
    int** c = &b;
    int val = **c;             // double dereference
}
```

**Why it fails**: IL has no `native int*` (pointer-to-pointer) type. Each level
of indirection beyond the first would require a managed wrapper. The verifier
cannot track the chain of indirections.

### Function pointers

```c
typedef int (*func_ptr)(int);

void UseFunctionPointer() {
    func_ptr f = &some_function;
    int result = f(42);        // indirect call
}
```

**Why it fails**: IL delegates require explicit delegate type declarations with
`Invoke` methods. The emitter would need to generate a delegate class for each
function pointer signature and emit `callvirt` on the delegate's `Invoke` method.
This is not yet implemented.

### Union types

```c
typedef union {
    int i;
    float f;
    double d;
} Value;
```

**Why it fails**: IL has no union concept. A union requires overlapping field
storage (`[FieldOffset]` with `[StructLayout(LayoutKind.Explicit)]`), but the
emitter generates standard sequential classes. Overlapping fields would also
violate type safety for managed references.

### Address-of local passed to function

```c
void swap(int* a, int* b) {
    int tmp = *a;
    *a = *b;
    *b = tmp;
}

void caller() {
    int x = 1, y = 2;
    swap(&x, &y);             // pass address of locals
}
```

**Why it fails**: `&x` on a local `int` would require `ldloca` to get a managed
pointer, but the callee expects `native int` (which is how `int*` maps). There
is no verifiable conversion from a managed pointer (`int32&`) to `native int`.
Pass-by-reference (`ref` / `out`) semantics would require a different calling
convention that the C source does not express.

### Compound literal arrays

```c
int* arr = (int[]){1, 2, 3, 4, 5};
```

**Why it fails**: The compound literal produces a temporary `int32[]` managed
array, but storing it into `int*` (`native int`) hits the same array-decay
problem. The managed array reference cannot be converted to a native pointer.

### Volatile + const qualified complex types

```c
const volatile int* volatile ptr;
```

**Why it fails**: IL supports `volatile.` as an instruction prefix and `initonly`
for const fields, but complex qualifier combinations on pointer types don't have
direct IL representations. The emitter does not model all qualifier permutations.

### Cast from managed reference to native int

```c
void ProcessData(void* data) {
    int* values = (int*)data;
    if (values[9] == 0) return;
}
```

**Why it fails**: `void*` is `object` in IL. Casting `object` to `native int`
(what `int*` maps to) would require `unbox` or `conv.i`, neither of which is
valid on a generic `object` reference. There is no verifiable path from a managed
reference to a raw pointer type.

---

## Summary

`ctoil` successfully translates a large subset of C into verifiable MSIL by
mapping C's type system onto managed equivalents:

| Works well | Requires PAL | Does not translate |
|---|---|---|
| Scalar arithmetic | String functions (`strlen`, `strcmp`, ...) | Array decay to pointer |
| Struct/class field access | File I/O (`fopen`, `fclose`, ...) | Mutable string buffers |
| Control flow (if, while, for, switch, goto) | Formatted output (`printf`, `sprintf`) | Multi-level pointer indirection |
| Function calls | Character classification (`isspace`, ...) | Function pointers |
| malloc → newobj | Win32 API helpers | Union types |
| String literals and concatenation | Memory operations (`memset`) | Non-string pointer arithmetic |
| Enum types | | Address-of local |
| Array indexing | | Compound literal arrays |
| Variadic functions | | Object → native int casts |
| void* → object coercion | | |
| Compound struct literals | | |
