# `ctoil` — C to IL Compiler

`ctoil` parses C source files and emits verifiable MSIL (.NET IL).  It
includes a tokenizer, preprocessor, semanticizer (parser), C emitter, and IL
emitter.

## Architecture

```
input.c
  │
  ▼
Tokenizer (tokenizer.c)       Lexes source into token stream
  │
  ▼
Preprocessor (preprocessor.c) Handles #define, #ifdef, #include
  │
  ▼
Semanticizer (semanticizer.c) Builds AST from token stream
  │
  ├──► C Emitter (emit/c/emit_c.c)     Re-emits C (roundtrip verification)
  │
  └──► IL Emitter (emit/il/emit_il.c)  Emits MSIL
         │
         ├── emit_il_ops.c    IL instruction wrappers (emit context pattern)
         ├── emit_il_stack.c  Shadow stack for type validation
         ├── il_typeinfo.c    C-to-IL type mapping
         └── standard_lib.c   PAL function resolution
```

See [`ast.md`](../../ast.md) for the AST node reference and
[`design.md`](../../design.md) for C-to-IL translation patterns.

## Source Files

### Core Pipeline

| File | Purpose |
|------|---------|
| `tokenizer.c` / `.h` | Lexer — produces token stream from C source |
| `preprocessor.c` / `.h` | Preprocessor — `#define`, `#ifdef`, `#include`, `#pragma` |
| `semanticizer.c` / `.h` | Parser — builds AST (types, variables, functions, basic blocks) |
| `tokens.h` | Token type enumeration |

### AST

| File | Purpose |
|------|---------|
| `ast.c` / `.h` | AST node types, basic blocks, variable/function definitions |
| `expressions.c` / `.h` | Expression tree nodes and operators |
| `partial_declaration.c` / `.h` | Incremental declaration building during parsing |
| `list.c` / `.h` | Generic pointer list used throughout the AST |

### Emitters

| File | Purpose |
|------|---------|
| `emit/c/emit_c.c` / `.h` | C emitter — walks AST and writes C source |
| `emit/il/emit_il.c` / `.h` | IL emitter — walks AST and writes MSIL |
| `emit/il/emit_il_ops.c` / `.h` | IL instruction wrappers — each emits one opcode and updates the shadow stack via explicit `emit_il_ctx` |
| `emit/il/emit_il_stack.c` / `.h` | Shadow evaluation stack — tracks CIL stack types during emission for validation |
| `emit/il/il_typeinfo.c` / `.h` | C type to IL type mapping, coercion, and IL keyword detection |
| `emit/il/standard_lib.c` / `.h` | Maps C stdlib calls to `PALIL::` managed shims |

### Linker

| File | Purpose |
|------|---------|
| `ctio.c` / `.h` | CTIO object format — compile, parse, and link `.ctio.il` files |

### Support

| File | Purpose |
|------|---------|
| `main.c` | CLI entry point — `emit`, `compile`, `link` commands |
| `malloc_tracked.c` / `.h` | Debug-build memory leak tracker |

## Build

From the repo root:

```
msbuild src\ctoil\ctoil.sln /p:Configuration=Release /p:Platform=x64
```

Output: `src\ctoil\x64\Release\ctoil.exe`

## Commands

### `emit` — Single-file IL emission

Produces IL that `ilasm` can assemble directly:

```
ctoil.exe emit [options] <input.c>
```

### `compile` — Produce a CTIO object

Produces a `.ctio.il` object file for later linking:

```
ctoil.exe compile [options] <input.c>
```

### `link` — Merge CTIO objects

Combines one or more `.ctio.il` files into a single linked IL file:

```
ctoil.exe link [options] <input1.ctio.il|@inputs.rsp> [input2.ctio.il ...]
```

Response files are supported for link inputs. Put one `.ctio.il` path per line
and pass it as `@inputs.rsp`; blank lines and lines beginning with `#` are
ignored.

### Options

| Option | Description |
|--------|-------------|
| `--il-pal <path>` | Path to `il_pal.il` PAL library |
| `-o <path>` | Output file path |
| `--continue-on-error` | Emit fallback stubs for unsupported patterns instead of failing (default: off) |
| `-h`, `--help` | Print usage |

## Typical Workflows

### Single-file (emit + ilasm)

```
ctoil.exe emit --il-pal src\PALIL\il_pal.il -o build\app.emitted.il src\app\main.c
ilasm build\app.emitted.il src\PALIL\il_pal.il /exe /output=build\app.il.exe
```

### Multi-file (compile + link + ilasm)

```
for %i in (src\app\*.c) do ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\ctio\%~ni.ctio.il %i
(for %i in (build\ctio\*.ctio.il) do @echo build\ctio\%~nxi) > build\ctio\objects.rsp
ctoil.exe link --il-pal src\PALIL\il_pal.il -o build\ctio\app.linked.il @build\ctio\objects.rsp
ilasm build\ctio\app.linked.il /exe /output=build\app.il.exe
```

## Self-Compile to IL

`ctoil` can compile its own source files to IL.  This is used as a validation
target — all 14 translation units should compile without error.

### Compile each source file to a CTIO object

```
for %i in (src\ctoil\*.c) do (
  src\ctoil\x64\Release\ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\self\%~ni.ctio.il %i
)
src\ctoil\x64\Release\ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\self\emit_c.ctio.il src\ctoil\emit\c\emit_c.c
src\ctoil\x64\Release\ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\self\emit_il.ctio.il src\ctoil\emit\il\emit_il.c
src\ctoil\x64\Release\ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\self\emit_il_ops.ctio.il src\ctoil\emit\il\emit_il_ops.c
src\ctoil\x64\Release\ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\self\emit_il_stack.ctio.il src\ctoil\emit\il\emit_il_stack.c
src\ctoil\x64\Release\ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\self\il_typeinfo.ctio.il src\ctoil\emit\il\il_typeinfo.c
src\ctoil\x64\Release\ctoil.exe compile --il-pal src\PALIL\il_pal.il -o build\self\standard_lib.ctio.il src\ctoil\emit\il\standard_lib.c
```

### Link into a single IL file

```
(for %i in (build\self\*.ctio.il) do @echo build\self\%~nxi) > build\self\objects.rsp
src\ctoil\x64\Release\ctoil.exe link --il-pal src\PALIL\il_pal.il -o build\self\ctoil.linked.il @build\self\objects.rsp
```

### Assemble with ilasm

```
ilasm build\self\ctoil.linked.il /exe /output=build\self\ctoil.il.exe
```

The 16 source files are:

| Directory | Files |
|-----------|-------|
| `src\ctoil\` | `ast.c`, `ctio.c`, `expressions.c`, `list.c`, `main.c`, `malloc_tracked.c`, `partial_declaration.c`, `preprocessor.c`, `semanticizer.c`, `tokenizer.c` |
| `src\ctoil\emit\c\` | `emit_c.c` |
| `src\ctoil\emit\il\` | `emit_il.c`, `emit_il_ops.c`, `emit_il_stack.c`, `il_typeinfo.c`, `standard_lib.c` |

## CTIO Object Format

The `compile` command produces CTIO/1 object files — text-based IL with
section markers that the linker uses for deduplication and merging:

```
; CTIO/1
; ctio-module: main_c_FBB05420
; ctio-kind: object
; ctio-entrypoint-candidate: 1

; ctio-section: types
.class public ...

; ctio-section: globals
.field public static ...

; ctio-section: init
.method public hidebysig ...

; ctio-section: methods
.method public hidebysig static ...

; ctio-section: end
```

The linker deduplicates types and globals by name, merges initializers into a
single `.cctor`, and resolves cross-module references.

## Character Type Mapping: `char[]` vs `string`

C character types are mapped to one of two IL types depending on context:

| C Declaration | IL Type | Mutable? | Example |
|---------------|---------|----------|---------|
| `char name[N]` (fixed-size array) | `char[]` | Yes | struct field `char buf[256]` → `char[] buf` |
| `char*` (pointer, non-const) | `string` | No | function param `char* dest` → `string dest` |
| `const char*` | `string` | No | `const char* msg` → `string msg` |
| String literal `"hello"` | `string` | No | `ldstr "hello"` |

### Rules

1. **Fixed-size `char` arrays** (`char name[N]`) become `char[]`.  The PAL
   provides C-equivalent implementations that operate on these mutable arrays
   (e.g., `strcpy_s(char[], uint64, string)` copies characters into the array).

2. **Character pointers** (`char*`, `const char*`) become `string`.  This
   includes struct fields declared as `char*` and function parameters.

3. **Managed strings are immutable.**  The IL emitter rewrites C buffer
   operations that target a `string` destination because the PAL cannot modify
   the caller's `string` reference through a parameter.

### Emitter Rewriting for String Destinations

When the first argument (destination) of a PAL function resolves to `string`,
the emitter checks the PAL IL file for a `@string-dest` annotation on the
corresponding `char[]` overload.  The annotation determines how to rewrite
the call.

#### PAL Annotations

Annotations are IL comments placed on the line before a `.method` declaration
in `il_pal.il`:

```
  // @string-dest: default
  .method public hidebysig static int32 strcpy_s(char[] dest, uint64 size, string src) cil managed {
```

Three modes are supported:

| Mode | Annotation | Behavior | Use For |
|------|-----------|----------|---------|
| **default** | `// @string-dest: default` | Create temp `char[8192]`, call PAL's `char[]` overload, convert back to `string` | Write-only destinations: `strcpy_s`, `strncpy_s`, `fread`, `fgets`, `_fullpath` |
| **modify** | `// @string-dest: modify` | Same as default, but prefills temp with current destination content | Read-modify-write: `strcat_s`, `_strlwr_s`, `_strupr_s`, `strncat_s` |
| **format** | `// @string-dest: format` | Convert C format via `PALIL::format_printf`, call `String.Format`, assign result | Format operations: `snprintf`, `sprintf_s` and their vararg overloads |

#### Generic Handler (`emit_il_string_dest_via_temp`)

For `default` and `modify` modes, the emitter generates:

```
// 1. Declare temp locals (ILASM merges multiple .locals init blocks)
.locals init (char[] __sd_buf_0, int32 __sd_ret_0)

// 2. Create zero-initialized temp char[524288]
ldc.i4 524288
newarr [mscorlib]System.Char
stloc __sd_buf_0

// 3. (modify mode only) Prefill temp with current destination content
ldloc dest              // or load via member access chain
ldloc __sd_buf_0
call int32 PALIL::copy_string_to_buffer(string, char[])
pop

// 4. Call PAL's char[] overload with temp as first arg
ldloc __sd_buf_0
<remaining args>
call int32 PALIL::strcpy_s(char[], uint64, string)
stloc __sd_ret_0

// 5. Convert temp back to string and store into destination
ldloc __sd_buf_0
call string PALIL::char_buffer_to_string(char[])
stloc dest              // or store via stfld chain

// 6. Push return value
ldloc __sd_ret_0
```

#### Format Handler (`emit_il_string_dest_format_op`)

For `format` mode, the emitter generates `String.Format` calls:

| C Call | Rewritten IL | Comment |
|--------|-------------|---------|
| `snprintf(dest, size, fmt, ...)` | `dest = String.Format(format_printf(fmt), ...)` | Format string converted from C to .NET |
| `sprintf_s(dest, size, fmt, ...)` | `dest = String.Format(format_printf(fmt), ...)` | Same as snprintf |

Format args are boxed into `object[]` and passed to `String.Format(string, object[])`.

#### Detection Flow

1. Check if first argument type has `il_typeinfo_attributes_string`
2. Call `emit_il_lookup_pal_string_dest_mode(function_name)` — scans `il_pal.il`
   for `@string-dest:` annotations on `char[]`-first-param overloads
3. Dispatch to `emit_il_string_dest_via_temp` (default/modify) or
   `emit_il_string_dest_format_op` (format)
4. If no annotation found (`NONE`), fall through to normal PAL call

#### Design Principles

- **No hardcoded function names** in the emitter — all behavioral dispatch is
  driven by PAL annotations.  Adding a new PAL function that writes to a
  `char[]` destination only requires adding the `@string-dest:` annotation.
- **default mode does NOT prefill** the temp buffer — `newarr` zero-initializes,
  which is safe for write-only operations.  This avoids stale data for
  functions like `fread` that don't null-terminate.
- **modify mode prefills** the temp via `copy_string_to_buffer` — needed for
  functions like `strcat_s` that read existing content.
- **format mode stays separate** — the PAL doesn't have varargs overloads for
  all format arg combinations, so `String.Format` handles them generically.
- Fixed buffer size of 524288 chars (512KB) is used for the temp.  This is
  acceptable for current usage but could be refined to use the size argument
  in the future.

The destination can be a local variable, function argument, or member access
chain (e.g., `obj->field`, `obj->a->field`).  For member access destinations,
the emitter loads the parent object chain, performs the operation, and stores
the result back via `stfld`.

When the destination is `char[]`, the normal PAL call is emitted — the PAL
function operates on the mutable array directly, matching C semantics.

### Type Resolution

The mapping is determined in `il_typeinfo.c`:

- `char` + dereference count > 0 → `string` (line ~828–840)
- `char` + array sizes list → `char[]` (line ~887–935, appends `[]` dimensions)

The `il_typeinfo_attributes_string` flag marks string types;
`il_typeinfo_attributes_array` marks array types.

## IL Keyword Quoting

C identifiers that collide with IL reserved words are automatically wrapped in
single quotes in the emitted IL.  The `is_il_keyword()` function in
`il_typeinfo.c` maintains the list:

`value`, `type`, `this`, `base`, `struct`, `object`, `method`, `ret`, `error`,
`array`, `operator`, `stream`, `field`, `init`, `nested`

For example, a C parameter named `operator` is emitted as `'operator'` so that
`ilasm` does not interpret it as a keyword.

## `char**` Parameter and Local Type Mapping

C uses `char**` for two distinct patterns — the IL type depends on the intended
semantics:

| C Usage | Notation | IL Type | Example |
|---------|----------|---------|---------|
| Array of strings (indexed) | `char* param[]` | `string[]` | `ctio_link_files_to_file(const char* input_paths[], ...)` |
| Pointer to string (write-back) | `char** param` | `string&` | `ctio_free_text(char** text)` |

### Rules

1. **Use `char* param[]` notation** for parameters that are array-indexed
   (`param[i]`).  The `[]` syntax tells the emitter to produce `string[]`,
   which supports `ldelem.ref` / `stelem.ref` for element access.

2. **Use `char** param` notation** for parameters that are single-pointer
   write-back (`*param = value`).  The emitter produces `string&` (managed
   pointer), which supports `ldind.ref` / `stind.ref`.

3. **Do not cast between these forms unnecessarily.**  A cast like
   `(const char**)array_variable` emits `castclass System.String` which
   incorrectly downcasts `string[]` to `string`.  If the parameter already
   accepts `char*[]`, pass the array directly without casting.

4. **`char**` locals** (e.g., from `void*` casts in qsort comparators) map to
   `string` in IL.  The emitter tracks the original C pointer depth
   (`source_dereference_count`) to distinguish `*local` on a `char**` local
   (pointer-level unwrap — no-op in IL) from `*local` on a `char*` local
   (character-at-0 access).

### Why Two Notations?

In C, `char* param[]` and `char** param` are equivalent for function
parameters.  But in the IL backend, callers of array-use functions pass
`string[]` values (from `newarr` allocations), while callers of byref-use
functions pass `&variable` (producing `string&` via `ldloca`).  These are
incompatible IL types — the parameter declaration must match what callers
provide.

## Multi-Level Member Chain Assignment

For nested member access in assignments like `(*ptr)->field->name = value`:

- The top-level assignment operator passes `simple_assignment` and `assignment`
  flags to the left-hand child expression.
- Inside the `expression_kind_operator` case for `->` / `.`, these flags must
  be **propagated** to the recursive call (not stripped to just
  `member_access`).
- The leaf field uses `simple_assignment_skip` to suppress its load (since the
  assignment stores into it rather than reading from it).
- Intermediate fields have `continue_member_chain = 1`, which prevents the
  skip from firing — their loads proceed normally regardless of flags.

This ensures that multi-level chains like `a->b->c = val` emit correct IL:
load `a`, load field `b`, then store into field `c` (skipping `c`'s load).

## Memory Leak Detection

In debug builds, `malloc_tracked.h` intercepts `malloc`/`free`/`realloc` and
maintains a running byte counter.  After all work completes, `main.c` asserts
the counter is zero.  See [`verification.md`](../../verification.md) for
details.
