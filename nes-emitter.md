# Adding an NES Emitter

`ctoil` started with MSIL because it is easy to validate, assemble, run, and
use for self-hosting checks. An NES target would keep the same C front end and semantic
model, but add a second backend that emits 6502-family assembly for the
Nintendo Entertainment System.

This document sketches how the current project could grow from "C to MSIL" into
"C to MSIL or NES assembly" without losing the verification discipline that made
self-compilation possible.

---

## Target Model

The NES uses a Ricoh 2A03 CPU, which is close to a MOS 6502, plus memory-mapped
PPU/APU/controller hardware. A practical `ctoil` NES backend should target an
assembler such as `ca65` and produce assembly plus a small runtime/PAL layer.

Key target constraints:

- 8-bit accumulator and index registers (`A`, `X`, `Y`)
- 16-bit addresses
- Small zero-page storage for fast temporaries and pseudo-registers
- Stack page at `$0100`, with limited space
- PRG ROM, CHR ROM/RAM, CPU RAM, PPU registers, APU registers, and mapper
  behavior determined by the cartridge format
- No operating system, file system, heap, or standard console I/O

The first NES target should intentionally support a small C subset:

- `uint8_t`, `int8_t`, `uint16_t`, `int16_t`, and simple `int`
- global/static data
- fixed-size arrays
- functions with simple scalar parameters
- local variables lowered to fixed stack-frame or zero-page slots
- explicit pointers only where the backend can prove the address space
- no recursion at first
- no dynamic allocation at first
- no host-style `FILE*`, process, or command-line APIs

---

## Architecture Changes

The current flow is:

```text
C source -> tokenizer -> parser/AST -> semanticizer -> IL emitter -> CTIO/link -> ILASM
```

An NES backend can reuse everything through semantic analysis:

```text
C source -> tokenizer -> parser/AST -> semanticizer -> NES emitter -> ca65/ld65 -> .nes
```

Recommended additions:

```text
src\ctoil\emit\nes\emit_nes.c
src\ctoil\emit\nes\emit_nes.h
src\ctoil\emit\nes\nes_ops.c
src\ctoil\emit\nes\nes_ops.h
src\PALNES\nes_pal.s
src\PALNES\nes_pal.h
src\PALNES\nes.cfg
```

The CLI could grow a target flag rather than a separate command:

```text
ctoil.exe emit --target il  ...
ctoil.exe emit --target nes ...
ctoil.exe compile --target il  ...
ctoil.exe compile --target nes ...
```

For multi-file NES builds, a CTIO-like object format may still be useful, but it
would need target-specific sections:

```text
; ctio-target: nes
; ctio-section: zeropage
; ctio-section: rodata
; ctio-section: data
; ctio-section: bss
; ctio-section: code
; ctio-section: vectors
```

The linker would merge sections into `ca65` assembly or directly into a
linker-ready module.

---

## Type and Storage Mapping

| C concept | NES lowering |
|---|---|
| `uint8_t`, `char` | one byte |
| `uint16_t`, pointer | two bytes, little-endian |
| `int` | preferably 16-bit for C-like arithmetic, configurable later |
| `bool` | one byte, `0` or `1` |
| global scalar | `.segment "BSS"` or `.segment "DATA"` |
| `const` data | `.segment "RODATA"` or PRG ROM |
| local scalar | compiler-assigned stack-frame slot or zero-page temp |
| fixed array | static storage or frame storage if small |
| struct | field offsets in byte-addressed memory |
| function call | explicit calling convention over stack/zero-page slots |

The first backend should avoid pretending the NES is a normal flat C runtime.
Address spaces should be explicit internally:

- CPU RAM
- PRG ROM
- PPU register range
- OAM DMA page
- controller ports
- mapper registers

Even if C source uses normal pointers, the NES emitter should know which address
space a pointer targets before allowing dereference or indexed writes.

---

## Calling Convention

A simple initial convention:

- Return 8-bit values in `A`
- Return 16-bit values in `A` low byte and `X` high byte
- Pass the first one or two byte-sized arguments in zero-page pseudo-registers
- Spill additional arguments to a compiler-managed call area
- Reserve zero-page temporaries such as `ctoil_tmp0`, `ctoil_tmp1`, and
  `ctoil_ptr0`
- Caller-saves all pseudo-registers unless a function is marked leaf/internal

Example support variables:

```asm
.segment "ZEROPAGE"
ctoil_arg0: .res 2
ctoil_arg1: .res 2
ctoil_ret0: .res 2
ctoil_tmp0: .res 2
ctoil_ptr0: .res 2
```

This is less elegant than a register allocator, but it makes early code
generation deterministic and easier to test.

---

## Example: Scalar Addition

C input:

```c
unsigned char add(unsigned char a, unsigned char b) {
    return a + b;
}
```

Possible NES assembly:

```asm
.proc _add
    ; a in ctoil_arg0, b in ctoil_arg1
    lda ctoil_arg0
    clc
    adc ctoil_arg1
    rts
.endproc
```

For a 16-bit `int` result:

```c
unsigned int add16(unsigned int a, unsigned int b) {
    return a + b;
}
```

```asm
.proc _add16
    lda ctoil_arg0
    clc
    adc ctoil_arg1
    sta ctoil_ret0

    lda ctoil_arg0+1
    adc ctoil_arg1+1
    tax                 ; high byte in X
    lda ctoil_ret0       ; low byte in A
    rts
.endproc
```

---

## Example: Global Variable

C input:

```c
unsigned char frame_count;

void tick(void) {
    frame_count++;
}
```

Possible NES assembly:

```asm
.segment "BSS"
_frame_count: .res 1

.segment "CODE"
.proc _tick
    inc _frame_count
    rts
.endproc
```

---

## Example: Array Fill

C input:

```c
void fill(unsigned char* buffer, unsigned char value, unsigned char count) {
    unsigned char i = 0;
    while (i < count) {
        buffer[i] = value;
        i++;
    }
}
```

Possible NES assembly:

```asm
.proc _fill
    ; buffer pointer in ctoil_arg0/ctoil_arg0+1
    ; value in ctoil_arg1
    ; count in ctoil_arg2
    ldy #$00
loop:
    cpy ctoil_arg2
    bcs done
    lda ctoil_arg1
    sta (ctoil_arg0),y
    iny
    bne loop
done:
    rts
.endproc
```

The first implementation can limit indexed pointer loops to 8-bit offsets. A
later pass can support page-crossing loops for larger buffers.

---

## Example: PPU Register Write

C input:

```c
#define PPUCTRL ((volatile unsigned char*)0x2000)

void enable_nmi(void) {
    *PPUCTRL = 0x80;
}
```

Possible NES assembly:

```asm
.proc _enable_nmi
    lda #$80
    sta $2000
    rts
.endproc
```

This is where the NES backend should deliberately support a small amount of
target-specific volatile pointer behavior. For arbitrary pointers, raw
dereference may still be rejected until the address space is known.

---

## Example: Main Loop Shape

C input:

```c
extern void wait_vblank(void);
extern void update_game(void);
extern void draw_sprites(void);

void main_loop(void) {
    while (1) {
        wait_vblank();
        update_game();
        draw_sprites();
    }
}
```

Possible NES assembly:

```asm
.proc _main_loop
loop:
    jsr _wait_vblank
    jsr _update_game
    jsr _draw_sprites
    jmp loop
.endproc
```

The generated ROM would also need reset/NMI/IRQ vectors and startup code that
initializes RAM, PPU state, and the stack before calling the C entrypoint.

---

## NES PAL Design

The current IL backend uses `src\PALIL\il_pal.il` as a platform abstraction layer
for file I/O, formatting, strings, memory helpers, and runtime glue. An NES
backend should use the same concept, but the PAL surface must match the console:

```text
C source -> calls PAL-like C declarations -> NES emitter -> src\PALNES\nes_pal.s
```

The NES PAL should not try to emulate desktop APIs that do not exist. Instead,
split PAL functions into three groups.

### 1. Portable helpers that can exist on NES

These are realistic and useful:

```c
void* memset(void* dest, int value, unsigned int count);
void* memcpy(void* dest, const void* src, unsigned int count);
int memcmp(const void* a, const void* b, unsigned int count);
unsigned int strlen(const char* text);
int strcmp(const char* a, const char* b);
char* strcpy(char* dest, const char* src);
```

NES PAL implementation:

- assembly routines in `src\PALNES\nes_pal.s`
- fixed calling convention matching the NES emitter
- no heap allocation
- routines tuned for byte loops and zero-page pointers

### 2. NES hardware PAL

These provide a clean API for PPU, controller, and cartridge behavior:

```c
void nes_wait_vblank(void);
void nes_ppu_write(unsigned short address, unsigned char value);
void nes_ppu_write_buffer(unsigned short address, const unsigned char* data, unsigned char count);
void nes_oam_dma(unsigned char page);
unsigned char nes_read_controller1(void);
void nes_set_scroll(unsigned char x, unsigned char y);
```

Possible PAL assembly:

```asm
.proc _nes_wait_vblank
wait:
    bit $2002
    bpl wait
    rts
.endproc

.proc _nes_read_controller1
    lda #$01
    sta $4016
    lda #$00
    sta $4016
    ; read and pack 8 buttons into A
    rts
.endproc
```

These PAL functions should be documented in `src\PALNES\nes_pal.h` so C programs
can include them without exposing assembly details.

### 3. Unsupported desktop PAL

These should be rejected or stubbed with explicit diagnostics for NES:

```c
FILE* fopen(const char* path, const char* mode);
int fclose(FILE* file);
int printf(const char* format, ...);
int fprintf(FILE* file, const char* format, ...);
int system(const char* command);
void* malloc(unsigned int size);
void free(void* ptr);
```

Some can later become debug-only features for emulator builds. For example,
`printf` could write to an emulator debug port if a target flag enables it, but
it should not silently pretend that a console exists on real NES hardware.

---

## PAL Metadata for NES

The self-hosting work showed that target behavior should live in PAL metadata,
not in emitter function-name tables. An NES PAL should follow the same pattern:

```asm
; @pal-target: nes
; @pal-call: nes_wait_vblank
; @pal-clobbers: A,X,Y
; @pal-return: void
.proc _nes_wait_vblank
    ...
.endproc

; @pal-target: nes
; @pal-call: nes_ppu_write
; @pal-params: uint16,uint8
; @pal-clobbers: A
; @pal-return: void
.proc _nes_ppu_write
    ...
.endproc
```

The NES emitter can scan metadata to know:

- symbol names
- parameter widths
- return location
- clobbered registers
- whether the function is safe during NMI
- whether the function touches PPU/APU/controller registers

This mirrors the IL PAL annotation approach and keeps target-specific knowledge
close to the target runtime.

---

## Build Output

A first NES build pipeline could produce:

```text
build\nes\game.s
build\nes\game.o
build\nes\game.nes
```

Possible commands:

```text
ctoil.exe emit --target nes -o build\nes\game.s src\game\main.c
ca65 build\nes\game.s -o build\nes\game.o
ld65 -C src\PALNES\nes.cfg build\nes\game.o src\PALNES\nes_pal.o -o build\nes\game.nes
```

For multi-file builds:

```text
ctoil.exe compile --target nes -o build\nes\main.ctno src\game\main.c
ctoil.exe compile --target nes -o build\nes\ppu.ctno src\game\ppu.c
ctoil.exe link --target nes -o build\nes\game.s @build\nes\objects.rsp
```

The extension name is only illustrative. A real implementation could reuse
`.ctio` with a target header or introduce a target-specific object extension.

---

## Testing Strategy

The NES backend should copy the discipline used for IL:

1. Parse and semanticize the same C tests where possible.
2. Add assembly pattern tests for emitted 6502 output.
3. Assemble with `ca65`.
4. Link with `ld65`.
5. Run small ROMs under an emulator in headless mode when available.
6. Compare emulator-observable output, such as RAM locations, controller polling
   state, or a known framebuffer/checksum.

Good early tests:

- scalar arithmetic
- branches and loops
- globals/statics
- array indexing
- struct field offsets
- PAL calls for `memset`, `memcpy`, PPU register writes, and controller reads
- reset/NMI vector generation

---

## Suggested Milestones

1. Emit assembly for leaf functions with 8-bit scalar math.
2. Add globals, labels, branches, and loops.
3. Add 16-bit arithmetic helpers.
4. Add fixed arrays and struct field offsets.
5. Add a small `PALNES` with memory helpers and reset/vector boilerplate.
6. Generate a minimal ROM that boots and writes a known RAM value.
7. Add PPU/controller PAL routines.
8. Add multi-file NES linking.
9. Consider debug-only emulator PAL features such as text logging.

The key is to keep MSIL as the correctness/reference backend while the NES
backend grows. The same C front end can serve both targets, but each PAL should
describe its own platform-specific behavior through metadata.
