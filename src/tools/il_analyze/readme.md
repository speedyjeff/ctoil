# `il_analyze`

`il_analyze` is a small multi-file C utility for inspecting emitted MSIL text (`.il`) from `ctoil`.

It is intended to be useful on its own **and** to serve as a realistic multi-translation-unit sample app for the repo. The tool reports:

- per-method instruction counts
- estimated maximum virtual stack depth
- declared `.maxstack`
- branch and call counts
- `PALIL::` call counts
- fallback-body detection (`unsupported IL fallback`)

## Source layout

- `main.c` - CLI entrypoint and argument parsing
- `il_analyze_model.*` - shared stats structures and accumulation
- `il_analyze_scan.*` - line scanning and IL signature helpers
- `il_analyze_stack.*` - simple instruction effect / stack estimation
- `il_analyze_parser.*` - file parser that walks methods and tallies stats
- `il_analyze_report.*` - report formatting

## Build (C native)

From the repo root:

```text
cl /nologo /TC .\src\tools\il_analyze\*.c /Fe:.\build\il_analyze.exe
```

## Build (IL via ctoil)

```text
for %i in (.\src\tools\il_analyze\*.c) do .\src\ctoil\x64\Release\ctoil.exe compile --il-pal .\src\PALIL\il_pal.il -o .\build\ctio\%~ni.ctio.il %i
(for %i in (.\build\ctio\*.ctio.il) do @echo build\ctio\%~nxi) > .\build\ctio\objects.rsp
.\src\ctoil\x64\Release\ctoil.exe link --il-pal .\src\PALIL\il_pal.il -o .\build\ctio\il_analyze.linked.il @.\build\ctio\objects.rsp
ilasm .\build\ctio\il_analyze.linked.il /exe /output=.\build\ctio\il_analyze.exe
```

## Usage

```text
.\build\il_analyze.exe [--details] [--top N] <file.il> [more.il...]
```

## Use with `ctoil` compile/link

`il_analyze` is the main multi-file CTIO case-study app in the repo, so it is a good target for the compile/link workflow:

The `link` step accepts explicit object paths or a response file with one object
path per line.

```text
for %i in (.\src\tools\il_analyze\*.c) do .\src\ctoil\x64\Release\ctoil.exe compile --il-pal .\src\PALIL\il_pal.il -o .\build\ctio\%~ni.ctio.il %i
(for %i in (.\build\ctio\*.ctio.il) do @echo build\ctio\%~nxi) > .\build\ctio\objects.rsp
.\src\ctoil\x64\Release\ctoil.exe link --il-pal .\src\PALIL\il_pal.il -o .\build\ctio\il_analyze.linked.il @.\build\ctio\objects.rsp
ilasm .\build\ctio\il_analyze.linked.il /exe /output=.\build\ctio\il_analyze.exe
.\build\ctio\il_analyze.exe .\build\ctio\il_analyze.linked.il
```

Compare the native and IL-built versions:

```text
.\build\il_analyze.exe .\build\ctio\il_analyze.linked.il
.\build\ctio\il_analyze.exe .\build\ctio\il_analyze.linked.il
```

Examples:

```text
.\build\il_analyze.exe .\build\test-output\il\strings.c.emitted.il
.\build\il_analyze.exe --details .\build\test-output\il\unsupported.c.emitted.il
.\build\il_analyze.exe --top 5 .\build\test-output\il\strings.c.emitted.il .\build\test-output\il\unsupported.c.emitted.il
```

## Notes

- This tool reads **IL text** emitted by `ctoil`; it does not parse PE binaries.
- The stack estimate is heuristic and meant for quick triage, not exact verifier emulation.
- The multi-file split is deliberate so this tool can be used later when bringing up multi-file IL emission.
