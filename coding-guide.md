# Writing IL-Friendly C

This guide describes how to write C code that translates cleanly to verifiable .NET IL
via `ctoil`. The goal is natural, readable C — with a few rules that avoid patterns
the managed runtime cannot verify.

## Mental Model

IL is a stack-based, type-safe bytecode. When `ctoil` translates your C:

- `const char*` → `string` (immutable managed reference)
- `char*` parameter (non-const) → `char[]` (mutable managed array, null-terminated)
- `char*` local variable → `string` (immutable; use `char buf[N]` for mutation)
- `char buf[N]` → `char[]` (mutable managed array)
- `struct Foo` → value type or class with fields
- `malloc` → `newobj` / `newarr`
- Stack variables → IL locals with type metadata

The managed runtime guarantees memory safety. Patterns that bypass this (raw pointer
math, reinterpret casts, overlapping storage) are rejected at translation time.

### How `char*` Parameters Work

When a function parameter is declared `char*` (without `const`), `ctoil` emits it as
`char[]` — a mutable, null-terminated managed array. This means modifications to the
buffer inside the function are visible to the caller, matching C pass-by-pointer
semantics:

```c
void to_upper(char* buffer) {        // char[] in IL — caller sees changes
    for (int i = 0; buffer[i] != '\0'; i++) {
        if (buffer[i] >= 'a' && buffer[i] <= 'z') {
            buffer[i] = buffer[i] - 32;
        }
    }
}
```

When the parameter is `const char*`, it stays as `string` (immutable):

```c
int count_chars(const char* text) {  // string in IL — read-only
    int n = 0;
    for (int i = 0; text[i] != '\0'; i++) n++;
    return n;
}
```

**Automatic conversions at call sites:**
- Passing a `string` to a `char[]` parameter → `string_to_char_buffer()` (creates null-terminated copy)
- Passing a `char[]` to a `string` parameter → `char_buffer_to_string()` (creates string from buffer)

**Exceptions** (parameters that stay as `string` even without `const`):
- Variadic functions (`printf`, `fprintf`, etc.) — format strings are never modified
- `char* argv[]` — maps to `string[]`, not `char[]`

---

## ✅ Supported Patterns

### Variables and Types

```c
int x = 5;                    // int32 local
long long big = 100;          // int64 local
size_t len = strlen(s);       // native int
float f = 3.14f;              // float32
double d = 2.718;             // float64
const char* name = "hello";   // string (immutable)
char* mutable_ptr;            // string in locals; char[] as function parameter
char buf[128] = {0};          // char[] (mutable array)
```

### Structs

```c
typedef struct Point {
    int x;
    int y;
} Point;

Point p = {0};
p.x = 10;
p.y = 20;

// Nested access works
typedef struct Rect {
    Point topLeft;
    Point bottomRight;
} Rect;

Rect r = {0};
r.topLeft.x = 5;             // Deep member assignment OK
```

### Arrays

```c
int numbers[10] = {0};
numbers[0] = 42;
int val = numbers[3];

// Array as function parameter
void process(int* items, int count) {
    for (int i = 0; i < count; i++) {
        items[i] = items[i] * 2;
    }
}
```

Single-dimensional variable-length arrays can be represented as managed arrays
when their element access remains single-dimensional:

```c
void fill(int n) {
    int items[n];                // ✅ int32[] allocated from n
    items[0] = 42;               // ✅ single-dimensional indexing
}
```

### Strings

```c
const char* greeting = "hello";
int len = strlen(greeting);
char ch = greeting[0];        // Indexed read OK

// String formatting into mutable buffers
char output[256] = {0};
snprintf(output, sizeof(output), "value: %d", 42);

// String comparison
if (strcmp(a, b) == 0) { ... }

// Non-const char* parameters receive a mutable char[] in IL:
void fill_buffer(char* dest, int size) {
    snprintf(dest, size, "result");   // Caller's buffer is modified ✅
}
```

### Control Flow

```c
// All standard control flow works
if (x > 0) { ... }
for (int i = 0; i < n; i++) { ... }
while (condition) { ... }
do { ... } while (condition);
switch (value) { case 1: ...; break; }

// Ternary
int result = (x > 0) ? x : -x;
```

### Functions

```c
// Regular functions
int add(int a, int b) { return a + b; }

// Variadic functions (varargs)
void log_message(const char* fmt, ...) { ... }

// Function pointers (translated to delegates)
typedef int (*compare_fn)(const void*, const void*);
```

### Pointer-to-Struct (Member Access)

```c
typedef struct Node {
    int value;
    struct Node* next;
} Node;

void set_value(Node* node, int val) {
    node->value = val;            // Arrow operator OK
    node->next = NULL;
}
```

### String Pointer Arithmetic (Limited)

```c
// Advancing a string pointer by an integer offset IS supported
// (translated to Substring internally)
char* text = "hello world";
char* slice = text + 6;          // OK: string + int
int diff = end - start;          // OK: string - string (gives length)
if (a < b) { ... }              // OK: string < string (pointer ordering)
```

---

## ❌ Patterns to Avoid

### Raw Pointer Arithmetic on Non-Strings

```c
// BAD: pointer increment on arrays/structs
int* p = array;
p++;                             // ❌ Not verifiable
int val = *(p + 3);              // ❌ Not verifiable

// GOOD: use explicit indexing
int val = array[3];              // ✅
```

### Pointer Dereference for Mutation

```c
// BAD: writing through dereferenced pointer
*ptr = 42;                       // ❌ Not verifiable (for managed types)

// GOOD: use named access
array[index] = 42;              // ✅
node->field = 42;               // ✅
```

### In-Place String Mutation

```c
// BAD: mutating string literals (string is immutable)
const char* text = get_text();
text[0] = 'X';                  // ❌ Not verifiable

// GOOD: use a mutable char[] buffer (local array)
char buf[128] = {0};
strcpy_s(buf, sizeof(buf), get_text());
buf[0] = 'X';                   // ✅ char[] is mutable

// GOOD: use a non-const char* parameter (becomes char[] in IL)
void uppercase_first(char* text) {
    if (text[0] >= 'a' && text[0] <= 'z') {
        text[0] = text[0] - 32;  // ✅ param is char[], caller sees change
    }
}
```

### Writing '\0' Into Managed Strings

```c
// BAD: managed strings are already nul-terminated
char* name = "hello";
name[3] = '\0';                 // ❌ Not verifiable

// GOOD: use Substring-style patterns
// ctoil models: text[len] = '\0' → Substring(0, len) when text is char*
// For actual truncation, use snprintf into a buffer:
char buf[128] = {0};
snprintf(buf, sizeof(buf), "%.*s", 3, name);  // ✅
```

### memmove / memcpy with Pointer Offsets

```c
// BAD: pointer math in memory operations
memmove(text, text + 1, strlen(text));  // ❌

// GOOD: use explicit index tracking or snprintf
int start = find_first_nonspace(text);
snprintf(result, size, "%s", text + start);  // ✅ (text + int is string slice)
```

### Array Decay to Pointer

```c
// BAD: treating array name as a movable pointer
char buf[64] = "hello";
char* p = buf;                  // ❌ Aliasing char* with char[] storage
p++;                            // ❌ Pointer arithmetic on managed ref

// GOOD: use index variables
int pos = 0;
char ch = buf[pos];            // ✅
pos++;
```

### Multidimensional Array / VLA Indexing

```c
// BAD: chained multidimensional indexing is not yet verifiable in IL
void set_cell(int rows, int cols, int matrix[rows][cols]) {
    matrix[0][0] = 42;           // ❌ currently emits fallback
}

// GOOD: flatten the storage and compute the offset explicitly
void set_cell_flat(int rows, int cols, int matrix[]) {
    matrix[0 * cols + 0] = 42;   // ✅ single-dimensional indexing
}
```

### Pointer Difference (Non-String)

```c
// BAD: raw pointer subtraction
int* end = array + len;
ptrdiff_t diff = end - start;   // ❌ Not modeled

// GOOD: use integer length directly
int diff = len;                 // ✅
```

### Bit-Fields

```c
// BAD: bit-fields are not modeled
struct Flags {
    unsigned int read : 1;      // ❌
    unsigned int write : 1;
};

// GOOD: use explicit mask constants
#define FLAG_READ  1
#define FLAG_WRITE 2
unsigned int flags = 0;
flags |= FLAG_READ;            // ✅
```

### Unions

```c
// BAD: unions are not modeled
union Data {
    int i;
    float f;                    // ❌
};

// GOOD: use separate variables or a tagged struct
typedef struct Data {
    int kind;
    int i_value;
    float f_value;
} Data;                         // ✅
```

### Compound Literals (Struct)

```c
// BAD: compound literals for structs
Point p = (Point){.x = 1, .y = 2};  // ❌

// GOOD: initialize then assign
Point p = {0};
p.x = 1;
p.y = 2;                       // ✅
```

### sizeof (Dynamic)

```c
// BAD: sizeof on variable expressions
int size = sizeof(*ptr);        // ❌ Not yet modeled

// GOOD: sizeof on type names works in limited contexts
// or use known constant sizes
int size = 4;                   // ✅ if you know it's int32
```

### Casting Managed References to Native Int

```c
// BAD: reinterpret-style casts
void* raw = (void*)my_string;  // ❌ Cannot cast managed ref to native int

// GOOD: keep references in their typed form
char* ref = my_string;         // ✅ Same managed type
```

---

## Translation Patterns

These show how common C idioms map to IL-friendly equivalents:

| C Pattern | IL-Friendly Rewrite |
|-----------|-------------------|
| `ptr++` on string | `ptr + 1` (becomes Substring) |
| `end - start` on strings | Direct subtraction (becomes length calc) |
| `*ptr` for char read | `ptr[0]` (indexed access) |
| `memcpy(dst, src, n)` | Use `snprintf` or array copy helpers |
| `text[i] = ch` on `const char*` | Use `char buf[]` or non-const `char*` param |
| `char* param` (non-const) | `char[]` in IL — caller sees mutations |
| `const char* param` | `string` in IL — read-only |
| `(type){...}` compound literal | Zero-init struct then assign fields |
| `arr + offset` | `arr[offset]` (indexed access) |
| Bit-fields | Integer flags with `\|=`, `&=`, masks |
| `union` | Tagged struct with separate fields |
| `sizeof(expr)` | Known constant or helper function |
| Pointer comparison `p < q` | Integer index comparison `i < j` |
| `free(ptr)` | Omit (GC handles deallocation) |

---

## Function Pointer / Delegate Pattern

```c
// Declare a typedef for the function pointer
typedef int (*comparator_fn)(int, int);

// Use it as a parameter
void sort(int* items, int count, comparator_fn cmp) {
    // ...
    if (cmp(items[i], items[j]) > 0) { ... }
}

// Pass a function by name
int ascending(int a, int b) { return a - b; }
sort(numbers, 10, ascending);  // ✅ Translated to delegate
```

---

## Memory Allocation

```c
// malloc translates to managed allocation (newarr or newobj)
int* buffer = (int*)malloc(count * sizeof(int));

// Use like an array after allocation
buffer[0] = 42;

// free() is a no-op (GC collects when unreachable)
free(buffer);
```

---

## Varargs

```c
// Variadic functions work — IL handles boxing automatically
void print_values(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int val = va_arg(args, int);       // ✅
    char* str = va_arg(args, char*);   // ✅
    va_end(args);
}
```

Note: Pointer-typed `va_arg` (e.g., `va_arg(args, int*)`) is not yet supported.

---

## Quick Checklist

Before writing a function, verify:

- [ ] No raw pointer arithmetic (`ptr++`, `ptr + n` on non-strings)
- [ ] No `*ptr = value` writes (use indexed access or struct member assignment)
- [ ] Use `const char*` for read-only string parameters; plain `char*` for mutable buffers
- [ ] No bit-fields or unions
- [ ] No pointer casts between managed reference types and integers
- [ ] No `memmove`/`memcpy` with pointer offset arguments
- [ ] Compound assignment only on leaf members (`a->x += 1` OK, `a->b->x += 1` also OK)
- [ ] Array access uses explicit indices, not pointer sliding
- [ ] PAL-specific behavior is described in PAL metadata/annotations, not hardcoded in `emit_il.c`
- [ ] Any generated buffer size comes from an explicit size argument or known bound, not a fixed temporary cap

---

## Self-Compile Notes

The `ctoil` compiler successfully compiles itself to IL. The codebase follows all rules
above. Key patterns used throughout:

- `snprintf(buf, sizeof(buf), "%.*s", len, str + offset)` for substring extraction
- `char buf[128] = {0}` for all mutable string work
- Explicit `int idx` variables instead of pointer advancement
- `for (int i = 0; ...)` loop-scoped declarations (C99 OK)
- Functions return `int` (success/failure) or `TypeInfo*` (nullable result)
- File-static variables for multi-value returns between tightly coupled functions

Additional rules learned from self-hosting fixes:

- Keep PAL function-specific knowledge out of the emitter. Put behavior metadata next
  to the PAL overload, such as `// @string-dest: default capacity=1`, and have the
  emitter scan that metadata.
- Do not use fixed temp buffers for potentially large generated text. Managed
  string-destination rewrites must size temp `char[]` buffers from the PAL capacity
  argument when one exists; otherwise large CTIO sections can be silently truncated.
- Treat C `sizeof(char)` as 1 byte even though managed `System.Char` is 2 bytes.
  `sizeof(char[N])` must produce `N`, not `2 * N`.
- Avoid pointer-style parsing in code that must self-compile. Prefer integer indexes
  into strings/arrays over advancing `char*` cursors, pointer subtraction, or
  `cursor += strlen(...)`.
- Be careful when building dynamic string search patterns inside self-compiled code.
  A local `char[]` pattern may select a `char[]` PAL overload that does not exist;
  prefer literal metadata tokens or add an explicit PAL overload before relying on it.
- After emitter changes, verify both stages: native-generated CTIO must match
  self-generated CTIO, and native-linked IL must match self-linked IL byte-for-byte.
