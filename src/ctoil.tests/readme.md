# `ctoil.tests`

Test runner for the `ctoil` compiler.  Every C source file is run through a
four-phase verification pipeline:

1. **Tokenize** — scan the file and reject invalid tokens
2. **Parse** — build the AST via the semanticizer
3. **C roundtrip** — emit C from the AST, re-parse, compare surfaces
4. **IL verification** — emit IL, check annotations, assemble with `ilasm`,
   verify with `peverify`, and run annotated executables

In debug builds, each phase is bracketed by the malloc tracker to catch memory
leaks (see [verification.md](../../verification.md)).

## Test Sources

The runner scans four locations in order:

| Directory | Contents |
|-----------|----------|
| `src/ctoil.tests/*.c` | Dedicated test files with IL annotations |
| `src/ctoil.tests/runtime/*.c` | Executable IL runtime-result tests |
| `src/ctoil/*.c` | Compiler source (self-compile) |
| `src/ctoil/*.h` | Compiler headers |

New `.c` files added to `src/ctoil.tests/` or `src/ctoil.tests/runtime/` are
discovered automatically.

### Test Files

| File | Coverage |
|------|----------|
| `arrays.c` | Array declarations, initialization, multi-dimensional |
| `asterisk.c` | Pointer declarations vs. multiplication disambiguation |
| `attributes.c` | Storage class specifiers, qualifiers (`const`, `static`, `volatile`) |
| `casts.c` | Type casts and conversions |
| `comma.c` | Comma operator in various contexts |
| `complex_declarations.c` | Nested structs, function pointers, multi-declarators |
| `compound_literals.c` | Compound literal expressions |
| `constants.c` | Integer, float, hex, octal, char literals |
| `controlflow.c` | `if`/`else`, `while`, `for`, `do-while`, `switch`, `goto` |
| `ctoil_needed.c` | Patterns needed for ctoil self-compile |
| `expression_examples.c` | Nested ternary, bitwise+logical combos, compound assignment |
| `functions.c` | Function declarations, definitions, prototypes |
| `il_smoke.c` | Minimal smoke tests for IL emission |
| `initializers.c` | Variable initializers, designated initializers |
| `keywords.c` | C keyword recognition |
| `math.c` | Arithmetic, logical operators, short-circuit evaluation |
| `member_access.c` | Struct member access (`.` and `->`) |
| `operators.c` | Unary, binary, assignment, comparison operators |
| `preprocessor_examples.c` | `#define`, `#ifdef`, `#include` handling |
| `storage.c` | `static`, `extern`, `typedef` |
| `strings.c` | String literals, adjacent concatenation, escape sequences |
| `types.c` | Structs, enums, unions, typedefs |
| `unsupported.c` | Patterns that emit `NotSupportedException` fallbacks |
| `varargs.c` | Variadic functions (`va_list`, `va_start`, `va_arg`) |
| `vla.c` | Variable-length arrays |

### Runtime Test Files

| File | Coverage |
|------|----------|
| `runtime/basic_control.c` | Executable arithmetic, loops, and switch results |
| `runtime/pal_file_io.c` | Basic `fopen`, `fputs`, `fgets`, `fclose` behavior |
| `runtime/pal_file_random_access.c` | `fwrite`, `fflush`, `fseek`, `fread`, `ftell`, `fgetc`, `ungetc`, `rewind` |
| `runtime/pal_formatting.c` | `snprintf`, `fprintf`, stdout/stderr capture |
| `runtime/pal_memory_buffers.c` | Heap-backed string buffers, `strcpy_s`, `strcat_s`, `strncpy_s`, `strncmp`, `free` |
| `runtime/pal_strings.c` | `strlen`, `strchr`, `strstr`, `strcmp` |
| `runtime/pal_string_dest.c` | String-destination PAL rewriting and formatted destinations |
| `runtime/pal_string_scanning.c` | `strncmp`, `strrchr`, `strtok_s` |

### Support Files

| File | Purpose |
|------|---------|
| `main.c` | Test runner entry point and file scanning |
| `verify_c.c` / `verify_c.h` | C roundtrip verification |
| `verify_il.c` / `verify_il.h` | IL emission, annotation checking, ilasm/peverify |
| `test_harness.h` | Shared helpers |

## IL Annotations

Test files use inline comments to control IL verification:

```c
// emit_il:file validate      // validate all functions in the file
// emit_il:skip               // skip this function
// emit_il:pattern <text>     // expect this IL substring (ordered)
// emit_il:expect-fallback    // expect NotSupportedException stub
// run: exit 0                // run emitted exe and expect this exit code
// run: stdout "ok\n"         // exact stdout match; supports \n, \r, \t
// run: stderr ""             // exact stderr match
```

See [verification.md](../../verification.md) for the full annotation reference.

## Build

The test project is built as part of the solution:

```
MSBuild src\ctoil\ctoil.sln /p:Configuration=Release /p:Platform=x64
```

## Run

```
.\src\ctoil\x64\Release\ctoil.tests.exe
```

To test a custom directory:

```
.\src\ctoil\x64\Release\ctoil.tests.exe path\to\source\directory\
```

### Output

```
[scan] src\ctoil.tests\*.c
[test] arrays.c
  [emit-c] build\test-output\c\arrays.c.emitted.c
  [emit-il] build\test-output\il\arrays.c.emitted.il (45 validated functions)
    [ilasm] ok
    [peverify] ok
...
```

On failure, emitted IL and log files are kept under `build\test-output\` for
inspection.

## Writing New Tests

1. Create a `.c` file in `src/ctoil.tests/`, or in `src/ctoil.tests/runtime/` for executable runtime checks
2. Add `// emit_il:file validate` at the top
3. Write C functions exercising the patterns to test
4. Add `// emit_il:pattern <text>` for specific IL checks
5. Mark unsupported patterns with `// emit_il:expect-fallback`
6. Add `run:` annotations when the file has `main` and should be executed
7. Run `ctoil.tests.exe` — the new file is picked up automatically
