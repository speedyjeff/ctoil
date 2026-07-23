# Verification Pipeline

This document describes how `ctoil` verifies its own output.  Every C source
file processed by the test runner goes through two independent verification
paths: a **C roundtrip** that confirms AST fidelity and an **IL verification**
that confirms the emitted IL assembles, passes PE verification, and runs when
runtime expectations are present.

---

## Test Runner Overview

The test runner lives in `src/ctoil.tests/main.c`.  When invoked without
arguments it scans four locations in order:

1. `src/ctoil.tests/*.c` — dedicated test files with annotations
2. `src/ctoil.tests/runtime/*.c` — executable IL runtime-result tests
3. `src/ctoil/*.c` — the compiler's own source (self-compile)
4. `src/ctoil/*.h` — the compiler's own headers

For each file the runner executes a four-phase pipeline:

```
┌─────────────────────────────────────────────────────────┐
│  Source file                                            │
│    │                                                    │
│    ▼                                                    │
│  [1] Tokenize ──── invalid token? ──► FAIL              │
│    │                                                    │
│    ▼                                                    │
│  [2] Parse (semanticizer) ──── error? ──► FAIL          │
│    │                                                    │
│    ▼                                                    │
│  [3] C roundtrip verification ──── mismatch? ──► FAIL   │
│    │                                                    │
│    ▼                                                    │
│  [4] IL verification ─ ilasm/peverify/run? ─► FAIL      │
│    │                                                    │
│    ▼                                                    │
│  PASS                                                   │
└─────────────────────────────────────────────────────────┘
```

In debug builds each phase is bracketed by the **malloc tracker** to detect
memory leaks (see [Memory Leak Detection](#memory-leak-detection-debug-builds)
below).

### Output Artifacts

All intermediate files are written under `build/test-output/`:

```
build/test-output/
  c/
    filename.emitted.c         ← emitted C source
    filename.roundtrip.c       ← re-emitted C (deleted on success)
    filename.emit.log          ← emitter stderr (deleted on success)
  il/
    filename.emitted.il        ← emitted IL source
    filename.emit.log          ← emitter stderr (deleted on success)
    filename.assembly.dll      ← assembled binary (deleted on success)
    filename.ilasm.log         ← ilasm output (deleted on success)
    filename.peverify.log      ← peverify output (deleted on success)
    filename.run.stdout        ← runtime stdout (deleted on success)
    filename.run.stderr        ← runtime stderr (deleted on success)
```

On failure, artifacts are kept for inspection and the path is printed.

---

## Phase 1 — Tokenization

The tokenizer (`src/ctoil/tokenizer.c`) scans the source file and produces a
stream of `tokenizer_token` values.  The test runner calls `tokenizer_open()`
then iterates with `tokenizer_next()` until `END_OF_FILE`.  If any token has
type `INVALID`, the file fails.

This phase catches lexer-level problems: unterminated strings, unrecognized
characters, and encoding issues.

---

## Phase 2 — Parsing

The semanticizer (`src/ctoil/semanticizer.c`) consumes the token stream and
builds the AST (see [ast.md](ast.md) for the node reference).  The test runner
calls `semanticizer_parse()` and checks for reported errors.  A parse failure
causes the file to fail and skips subsequent phases.

The resulting `semanticizer_context` contains:
- `all_types` — every `type_def` (structs, enums, unions, typedefs)
- `all_variables` — every global `variable_def`
- `all_functions` — every `function_def`

This context is shared with both verification phases.

---

## Phase 3 — C Roundtrip

**Goal:** Confirm that the AST accurately represents the original source by
emitting C and verifying the output parses back to the same semantic surface.

### How it Works

```
Original Source ──parse──► AST₁ ──emit C──► emitted.c
                                                │
emitted.c ──parse──► AST₂ ──emit C──► roundtrip.c
                                                │
roundtrip.c ──parse──► AST₃
```

The runner then compares:
1. `AST₁` vs `AST₂` — did the emitted C parse to the same surface?
2. `AST₂` vs `AST₃` — is the emitter idempotent?

### Surface Matching

The comparison is **surface-level**, not a deep AST diff.  It checks:

| Property | Comparison |
|----------|-----------|
| Type count | `all_types.length` must match |
| Variable count | `all_variables.length` must match |
| Function count | `all_functions.length` must match |
| Each variable | Name and `variable_kind` must match |
| Each function | Name, return type, and `function_kind` must match |

This catches structural problems (lost declarations, renamed identifiers,
missing types) without being brittle to whitespace or formatting changes.

### The C Emitter

The C emitter (`src/ctoil/emit/c/emit_c.c`) walks the AST and writes valid
C source code.  Its entry point is:

```c
int emit_source_c_to_file(semanticizer_context* context, FILE* output);
```

It processes the AST in three phases:
1. **Types** — emits `typedef struct { ... } name;` and `enum { ... }` definitions
2. **Variables** — emits global variable declarations and `#define` macros
3. **Functions** — emits function declarations and definitions with full bodies

Expression emission is recursive, walking `left`/`right` subtrees and adding
parentheses based on context.  Basic blocks are emitted in order with proper
indentation tracking.

---

## Phase 4 — IL Verification

**Goal:** Confirm that the emitted IL is valid MSIL that assembles correctly
and passes PE verification.  Optionally, check that specific IL patterns appear
in the output.

### Annotation Format

IL verification is controlled by inline comments in the source file.  The
test runner parses these annotations before emitting IL.

#### File-Level Defaults

Apply to every function/type in the file unless overridden:

```c
// emit_il:file validate      // enable IL validation for all functions
// emit_il:file skip          // disable IL validation for all functions (default)
// run: exit 0                // run emitted exe and expect this exit code
// run: stdout "ok\n"         // exact stdout match; supports \n, \r, \t
// run: stderr ""             // exact stderr match
```

#### Per-Function Directives

Place these immediately before a function definition:

```c
// emit_il:validate           // enable validation for this function
// emit_il:skip               // skip validation for this function
// emit_il:pattern <text>     // expect this substring in the emitted IL (ordered)
// emit_il:expect-fallback    // expect a NotSupported fallback stub
```

Multiple `pattern` annotations can appear before one function.  They are
checked **in order** — each pattern must appear after the previous one in the
emitted IL.

#### Per-Type Directives

Same syntax, placed before `typedef struct`, `struct`, `union`, or `enum`:

```c
// emit_il:pattern .field public int32  x
// emit_il:expect-fallback
// emit_il:pattern bit field b is not supported in IL
typedef struct { int x; int b : 1; } MyStruct;
```

### How it Works

```
Source file ──parse annotations──► expectations[]
                │
                ▼
AST ──emit IL──► emitted.il
                │
                ├── [Pattern check] For each validated function:
                │     Extract method text from emitted IL
                │     Check fallback / pattern expectations
                │
                ├── [ilasm] Assemble emitted.il + il_pal.il → assembly.dll
                │
                ├── [peverify] Verify assembly.dll (if peverify available)
                │
                └── [runtime] Run assembly.exe when run: expectations exist
```

### Annotation Discovery

The test runner reads the source file line-by-line and:

1. **Collects function modes** — Tracks `validate`/`skip` state.  When a
   function signature is found (identifier followed by `(`), the pending
   mode is assigned to that function.

2. **Collects pattern expectations** — Accumulates `pattern` lines and
   `expect-fallback` flags.  When a function signature is found, the
   accumulated patterns are bound to that function.

3. **Collects type expectations** — Same logic but triggered by lines
   starting with `typedef`, `struct`, `union`, or `enum`.

4. **Collects runtime expectations** — File-level `run:` lines are applied to
   the emitted executable after `ilasm` and `peverify`.

### Pattern Matching

For each validated function the runner:

1. Extracts the method text from `.method` to `} // end of method`
2. Checks if the method contains `"unsupported IL fallback"`:
   - If `expect-fallback` was set: the fallback is expected → **PASS**
   - If `expect-fallback` was NOT set: the fallback is unexpected → **FAIL**
3. If no fallback, checks each pattern with `strstr()` in order:
   - The search cursor advances after each match
   - If any pattern is not found → **FAIL**

**Pattern tips:**
- Use stable opcode prefixes: `ldc.i4`, `ldarg`, `stloc`, `add`, `sub`, `mul`
- Use label prefixes for control flow: `brfalse if_false_`, `brtrue logical_true_`
- Use type patterns for fields: `.field public int32  x`
- Label suffixes contain random numbers — match only the prefix

**Limits:**
- Maximum 16 patterns per function (`MAX_IL_PATTERNS_PER_FUNCTION`)
- Maximum 128 characters per pattern (`MAX_IL_PATTERN_LENGTH`)

### IL Assembly (ilasm)

After pattern checking, the runner invokes `ilasm.exe`:

```
ilasm /dll /output=assembly.dll emitted.il il_pal.il
```

If the emitted IL contains `.entrypoint`, the target switches to `/exe`.
The PAL library (`src/PALIL/il_pal.il`) provides managed implementations of
C standard library functions (printf, malloc, strlen, etc.).

Tool discovery order:
1. `%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\ilasm.exe`
2. `%WINDIR%\Microsoft.NET\Framework\v4.0.30319\ilasm.exe`
3. `PATH` search

### PE Verification (peverify)

If `peverify.exe` is found, the runner verifies the assembled binary:

```
peverify /nologo assembly.dll
```

This confirms that the IL is **verifiable** — all stack operations are type-safe,
all branches target valid offsets, and the metadata is well-formed.

Tool discovery order:
1. `C:\Program Files (x86)\Microsoft SDKs\Windows\v10.0A\bin\NETFX 4.8.1 Tools\x64\PEVerify.exe`
2. `%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\peverify.exe`
3. `%WINDIR%\Microsoft.NET\Framework\v4.0.30319\peverify.exe`
4. `PATH` search

If peverify is not installed, this step is silently skipped.

### Runtime Verification

If a source file contains any `run:` annotation, the emitted IL must contain
`.entrypoint` and is assembled as an executable.  After PE verification the
runner invokes the executable, captures stdout and stderr separately, and checks
only the expectations specified by the file:

```c
// emit_il:file validate
// run: exit 0
// run: stdout "answer=42\n"
// run: stderr ""

int main() {
    printf("answer=%d\n", 42);
    return 0;
}
```

Runtime output checks are exact byte-for-byte text comparisons after unescaping
`\n`, `\r`, `\t`, quotes, and backslashes in the annotation text.

---

## Memory Leak Detection (Debug Builds)

In debug builds (`_DEBUG` defined), the **malloc tracker**
(`src/ctoil/malloc_tracked.h` / `malloc_tracked.c`) replaces the standard
`malloc`, `free`, and `realloc` with instrumented versions that maintain a
running byte counter.  This provides an automatic leak check for every phase of
every test file — if any phase leaks memory, the test fails.

### How It Works

The header uses macros to redirect standard allocator calls:

```c
#ifdef _DEBUG
#define malloc(size)       malloc_tracked(size, __FILE__, __LINE__)
#define free(ptr)          free_tracked(ptr, __FILE__, __LINE__)
#define realloc(ptr, size) realloc_tracked(ptr, size, __FILE__, __LINE__)
#endif
```

Every allocation adds its byte count to a global counter; every free subtracts
the block size (obtained via `_msize()`).  `realloc` adjusts the delta
accordingly.  Zero-size allocations return `NULL` and are not counted — this
avoids platform-specific accounting differences.

### API

| Function | Purpose |
|----------|---------|
| `malloc_tracked_reset(int enable_logging)` | Reset the byte counter to zero.  If `enable_logging` is non-zero, every `malloc`/`free` prints the pointer and source location to stdout. |
| `malloc_tracked_get_allocated()` | Return the current net allocation count (bytes allocated minus bytes freed since last reset). |

### Test Runner Integration

The test runner resets the tracker before each phase and checks for zero after:

```
                        ┌── malloc_tracked_reset() ──┐
                        │                            │
 [1] Tokenize           │  tokenizer_open()          │
                        │  tokenizer_next() ...      │
                        │  tokenizer_close()         │
                        │                            │
                        ├── get_allocated() == 0? ───┤
                        │                            │
                        ├── malloc_tracked_reset() ──┤
                        │                            │
 [2] Parse + Emit + IL  │  semanticizer_parse()      │
                        │  verify_c()                │
                        │  verify_il()               │
                        │  semanticizer_destroy()    │
                        │                            │
                        └── get_allocated() == 0? ───┘
```

If the net byte count is non-zero after either phase, the runner prints
`[memory] unfreed bytes: N` and returns failure.  This catches:

- **Missing `free()` calls** — e.g., a code path that returns early without
  freeing a buffer
- **Destroy functions that skip child nodes** — e.g., `ast_destroy()` not
  walking a subtree
- **Realloc-related leaks** — the tracker correctly accounts for the old
  allocation being freed when `realloc` succeeds

### Logging Mode

When `malloc_tracked_reset(1)` is called (logging enabled), every allocation
and free prints a line:

```
*alloc  0x00007FF...  tokenizer.c:142
*free   0x00007FF...  tokenizer.c:580
```

This is useful for tracking down the exact source of a leak.  Redirect the
output to a file and run the Perl analysis script:

```
ctoil.tests.exe > malloc.log
perl src\tools\parse_malloc_tracked.pl malloc.log
```

The script (`src/tools/parse_malloc_tracked.pl`) parses the `*alloc` / `*free`
lines, matches them by address, and prints:
1. **Unmatched allocations** — addresses that were allocated but never freed,
   with the source file and line where the allocation occurred
2. **Double frees** — addresses that were freed more than once

### Main Binary

The same tracker is integrated in `src/ctoil/main.c`.  The standalone `ctoil`
binary resets the tracker at startup and checks for zero before exit:

```c
#ifdef _DEBUG
    malloc_tracked_reset(0);
#endif
    // ... process files ...
#ifdef _DEBUG
    int64_t unfreed_memory = malloc_tracked_get_allocated();
    if (unfreed_memory != 0) {
        printf("unfreed memory: %lld\n", unfreed_memory);
        return 1;
    }
#endif
```

This ensures that every code path through the compiler — not just the test
files — is leak-checked in debug builds.

### Release Builds

In release builds (`_DEBUG` not defined), the macros are absent and the
standard `malloc`/`free`/`realloc` from `<malloc.h>` are used directly.  The
tracker functions compile to no-ops, so there is zero overhead.

---

## Annotation Examples

### Minimal — Just Validate

Every function in the file is validated (assembly + peverify) with no specific
pattern checks:

```c
// emit_il:file validate

int Add(int a, int b) { return a + b; }
int Sub(int a, int b) { return a - b; }
```

### Pattern Checking

Verify specific IL opcodes appear in the emitted method:

```c
// emit_il:file validate

// emit_il:pattern ldc.i4 0x2A
// emit_il:pattern ret
int ConstantFunction() {
    return 42;
}

// emit_il:pattern ldarg a
// emit_il:pattern ldarg b
// emit_il:pattern add
// emit_il:pattern stloc sum
int AddWithLocal(int a, int b) {
    int sum = a + b;
    return sum;
}
```

### Expected Fallback

Functions that cannot be translated to verifiable IL emit a stub that throws
`NotSupportedException`.  Mark these with `expect-fallback`:

```c
// emit_il:expect-fallback
int PointerArithmetic(int* p) {
    return *(p + 1);
}
```

The test fails if the emitter produces real IL for an expected-fallback
function, or if it produces a fallback for a function without the annotation.

### Mixed File

```c
// emit_il:file validate

// emit_il:pattern mul
int Multiply(int a, int b) { return a * b; }

// emit_il:skip
int SkippedFunction() { return 0; }

// emit_il:expect-fallback
int Unsupported(int** p) { return **p; }
```

### Type Patterns

Verify struct field layout in the emitted IL:

```c
// emit_il:pattern .field public int32  a
// emit_il:pattern .field public float32  b
struct Point { int a; float b; };
```

### Fallback Type Patterns

Verify that unsupported features produce a marker:

```c
// emit_il:expect-fallback
// emit_il:pattern bit field b is not supported in IL
typedef struct { int a; int b : 1; } BitFieldStruct;
```

### Runtime Result Check

Verify that emitted IL is not only valid, but produces the expected observable
result:

```c
// emit_il:file validate
// run: exit 0
// run: stdout "sum=7\n"
// run: stderr ""

int main() {
    printf("sum=%d\n", 3 + 4);
    return 0;
}
```

---

## Running Tests

### Full Suite

```
.\src\ctoil\x64\Release\ctoil.tests.exe
```

### Runtime Corpus Only

```
.\src\ctoil\x64\Release\ctoil.tests.exe c:\Users\jeffschw\source\repos\ctoil\src\ctoil.tests\runtime\
```

### Typical Output

```
[scan] src\ctoil.tests\*.c
[test] arrays.c
  [emit-c] build\test-output\c\arrays.c.emitted.c
  [emit-il] build\test-output\il\arrays.c.emitted.il (45 validated functions)
    [ilasm] ok
    [peverify] ok
[test] math.c
  [emit-c] build\test-output\c\math.c.emitted.c
  [emit-il] build\test-output\il\math.c.emitted.il (18 validated functions)
    [ilasm] ok
    [peverify] ok
...
```

### Failure Output

```
[test] broken.c
  [emit-il] failed to find expected IL pattern for MyFunction: add
  [emit-il] kept emitted IL for inspection: build\test-output\il\broken.c.emitted.il
    [emit-il] diagnostics: build\test-output\il\broken.c.emit.log
```

On failure the emitted IL and log files are preserved for debugging.

---

## Writing New Tests

1. Create a `.c` file in `src/ctoil.tests/`
2. Add `// emit_il:file validate` at the top to enable IL validation
3. Write C functions exercising the patterns you want to test
4. Add `// emit_il:pattern <text>` annotations for specific IL checks
5. Mark functions that should fall back with `// emit_il:expect-fallback`
6. Mark functions to skip with `// emit_il:skip`
7. For executable runtime tests, place the file in `src/ctoil.tests/runtime/`
   and add `run:` expectations next to `emit_il:file validate`
8. Run `ctoil.tests.exe` — the new file is discovered automatically

**Guidelines:**
- Pattern annotations must be in the same order as the IL opcodes they match
- Use `// emit_il:skip` for functions with intentionally unsupported C patterns
  that you don't want validated
- For functions without any annotation in a `file validate` file, the function
  is still validated (assembly + peverify) — just no pattern checks
- The C roundtrip runs unconditionally for every file; no annotations needed
