# `ctoil`

An acquaintance shared a project they were starting - building classic NES games using only technology from the era.  So all their games were going to be written in NES assembly.  That sounded awful to me and I felt that a C (from that era) transpiler to NES assembly would be way better.  So this project was created, though using MSIL as a proxy for a machine code that is lower than a high level language (since it is easily validatable).  The NES portion would be a project for another day, but this C to MSIL transpiler is now capable of building itself and running in C.  

`ctoil` parses C source and emits MSIL. The repository also includes:

- `src\ctoil` - the compiler/emitter
- `src\PALIL\il_pal.il` - the static managed PAL used by emitted IL
- `src\tools\cli_stats` - a small real-world C tool used as an end-to-end target
- `src\tools\il_analyze` - a multi-file IL inspection tool that reports method counts, call density, and estimated stack usage

## Build `ctoil`

Run this from the repo root in a shell where `msbuild`, `cl`, and `ilasm` are on `PATH`:

```text
msbuild .\src\ctoil\ctoil.sln /p:Configuration=Release /p:Platform=x64
```

That produces:

```text
.\src\ctoil\x64\Release\ctoil.exe
```

## Commands

`ctoil.exe` requires a verb as its first argument:

```text
ctoil.exe emit ...
ctoil.exe compile ...
ctoil.exe link ...
```

- `emit` writes IL for a single C translation unit
- `compile` writes a CTIO object (`.ctio.il`) for a single translation unit
- `link` merges one or more CTIO objects into a linked IL file

Use `ctoil.exe help` or `ctoil.exe -h` to print the built-in usage text.

## Typical workflow

### Single-file

Use `emit` to produce IL that `ilasm` can assemble directly:

```text
.\src\ctoil\x64\Release\ctoil.exe emit --il-pal .\src\PALIL\il_pal.il -o .\build\output.emitted.il input.c
ilasm .\build\output.emitted.il .\src\PALIL\il_pal.il /exe /output=.\build\output.il.exe
```

### Multi-file

Use `compile` per file, then `link` to merge CTIO objects into assemblable IL:

```text
for %i in (.\src\app\*.c) do .\src\ctoil\x64\Release\ctoil.exe compile --il-pal .\src\PALIL\il_pal.il -o .\build\ctio\%~ni.ctio.il %i
(for %i in (.\build\ctio\*.ctio.il) do @echo build\ctio\%~nxi) > .\build\ctio\objects.rsp
.\src\ctoil\x64\Release\ctoil.exe link --il-pal .\src\PALIL\il_pal.il -o .\build\ctio\app.linked.il @.\build\ctio\objects.rsp
ilasm .\build\ctio\app.linked.il /exe /output=.\build\ctio\app.exe
```

Link inputs must be explicit paths or a response file with one CTIO input path
per line:

```text
.\src\ctoil\x64\Release\ctoil.exe link --il-pal .\src\PALIL\il_pal.il -o .\build\ctio\app.linked.il @.\build\ctio\objects.rsp
```

If the input does not produce an executable entrypoint, assemble as a library with `/dll` instead of `/exe`.

## Self-compile

`ctoil` can compile its own source files to IL:

```text
for %i in (.\src\ctoil\*.c .\src\ctoil\emit\c\emit_c.c .\src\ctoil\emit\il\emit_il.c .\src\ctoil\emit\il\il_typeinfo.c .\src\ctoil\emit\il\standard_lib.c) do .\src\ctoil\x64\Release\ctoil.exe compile --il-pal .\src\PALIL\il_pal.il -o .\build\self\%~ni.ctio.il %i
(for %i in (.\build\self\*.ctio.il) do @echo build\self\%~nxi) > .\build\self\objects.rsp
.\src\ctoil\x64\Release\ctoil.exe link --il-pal .\src\PALIL\il_pal.il -o .\build\self\ctoil.linked.il @.\build\self\objects.rsp
ilasm .\build\self\ctoil.linked.il /exe /output=.\build\self\ctoil.il.exe
```

## Documentation

- [`coding-guide.md`](coding-guide.md) — How to write C that translates cleanly to verifiable IL
- [`design.md`](design.md) — C-to-IL translation patterns with code examples
- [`nes-emitter.md`](nes-emitter.md) — How the project could grow an NES assembly emitter and PAL
- [`ast.md`](ast.md) — AST node types, expression trees, and memory management
- [`verification.md`](verification.md) — How the C roundtrip and IL verification pipelines work

## Sample tools

See the individual tool readmes for C-native and IL build steps:

- [`src\tools\cli_stats\readme.md`](src/tools/cli_stats/readme.md) - single-file sample
- [`src\tools\il_analyze\readme.md`](src/tools/il_analyze/readme.md) - multi-file sample
