# `cli_stats`

Small command-line utility for counting basic text statistics in a file or directory.

The tool is intentionally written as normal C and uses standard CRT / Win32 APIs directly for file access, path handling, temp files, and the optional self-test flow.

It intentionally exercises the same kinds of external APIs that `ctoil` already uses:

- CRT file I/O (`fopen`, `fgetc`, `fclose`, `fputs`, `fflush`)
- CRT string helpers (`strlen`, `strcmp`, `strcpy_s`, `sprintf_s`)
- CRT character classification (`isspace`, `isalnum`, `isalpha`, `isdigit`)
- Win32 path, temp-file, and process helpers (`GetFileAttributesA`, `GetTempPathA`, `GetTempFileNameA`, `DeleteFileA`)

The reported stats include:

- lines
- words
- comment markers (`//` and `/*`)
- characters
- alphabetic characters
- digits
- bytes

## Build (C native)

From the repo root:

```text
cl /nologo /TC .\src\tools\cli_stats\cli_stats.c /Fe:.\build\cli_stats.exe
```

## Build (IL via ctoil)

For a single-file tool, use the `emit` verb to produce IL that `ilasm` can assemble directly:

```text
.\src\ctoil\x64\Release\ctoil.exe emit --il-pal .\src\PALIL\il_pal.il -o .\build\cli_stats.emitted.il .\src\tools\cli_stats\cli_stats.c
ilasm .\build\cli_stats.emitted.il .\src\PALIL\il_pal.il /exe /output=.\build\cli_stats.il.exe
```

Alternatively, use `compile` + `link` (the same flow used for multi-file apps):

```text
.\src\ctoil\x64\Release\ctoil.exe compile --il-pal .\src\PALIL\il_pal.il -o .\build\cli_stats.ctio.il .\src\tools\cli_stats\cli_stats.c
.\src\ctoil\x64\Release\ctoil.exe link --il-pal .\src\PALIL\il_pal.il -o .\build\cli_stats.linked.il .\build\cli_stats.ctio.il
ilasm .\build\cli_stats.linked.il /exe /output=.\build\cli_stats.il.exe
```

## Usage

```text
.\build\cli_stats.exe <file-or-directory> [-l|-w|-c|-m] [--report] [--self-test] [--verbose]
```

If no stat option is provided, it prints the full summary.

## Why it matters for IL

This tool is used as a realistic `ctoil` -> MSIL target:

- the C source stays natural and calls the expected CRT / Win32 APIs
- during IL emission, unresolved external calls are mapped to same-name `PALIL::<method>` shims
- the PAL lives in `.\src\PALIL\il_pal.il`
- when a new external is not modeled yet, the failure clearly identifies the missing PAL surface that needs to be added

## Options

- `-l` line count
- `-w` word count
- `-c` comment marker count
- `-m` character count
- `--report` write the summary to a temporary file
- `--self-test` exercise the Win32 process/temp-file path
- `--verbose` print each scanned file while processing

## Examples

```text
.\build\cli_stats.exe .\src\tools\cli_stats\cli_stats.c
.\build\cli_stats.exe .\src\tools\cli_stats\cli_stats.c -w
.\build\cli_stats.exe .\src\tools\cli_stats\cli_stats.c -c
.\build\cli_stats.exe .\src\ctoil -l
.\build\cli_stats.exe .\src\tools\cli_stats\cli_stats.c --report --self-test
```

The IL-built version works the same way:

```text
.\build\cli_stats.il.exe .\src\tools\cli_stats\cli_stats.c
.\build\cli_stats.il.exe .\src\tools\cli_stats\cli_stats.c -w
```

## `ctoil` -> ILasm flow

```text
.\src\ctoil\x64\Release\ctoil.exe emit --il-pal .\src\PALIL\il_pal.il -o .\build\cli_stats.emitted.il .\src\tools\cli_stats\cli_stats.c
ilasm .\build\cli_stats.emitted.il .\src\PALIL\il_pal.il /exe /output=.\build\cli_stats.il.exe
.\build\cli_stats.il.exe .\src\tools\cli_stats\cli_stats.c -w
```
