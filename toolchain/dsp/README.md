<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 synthesizer tools

## Play a patch

Build the compact emulator and shell disk on a host with SDL2.

```sh
make build/cons32-desktop build/kernel.c32n build/shell.img
cp build/shell.img build/dsp-demo.img
build/cons32-desktop --graphics v2 --disk build/dsp-demo.img build/kernel.c32n
```

At the CONS-32 prompt run these commands. Press Q to finish each playback.

```text
DSP INFO
DSP LOAD /SYS/SOUND/TONE.DSP
DSP PLAY
DSP INFO /SYS/SOUND/ECHO.DSP
DSP LOAD /SYS/SOUND/ECHO.DSP
DSP PLAY
DSP DROP
```

LOAD installs a silent instrument. PLAY starts its default settings. To install
your own assembled image, close the emulator, then run
`build/cons32-disk build/dsp-demo.img put build/ACID.DSP /SYS/SOUND/ACID.DSP`
and start it again. Use [LIBSND](../../spec/abi/libsnd-v1.md#programmable-synthesis)
for live edits. Build 51 supports offline file inspection with the updated
shell disk. Playing a patch requires the programmable audio device.

## Assemble and inspect

Build and run the host tools from the repository root.

```sh
make build/cons32-dsp
build/cons32-dsp asm toolchain/dsp/examples/tone.asm -o build/TONE.DSP
build/cons32-dsp asm toolchain/dsp/examples/echo.asm -o build/ECHO.DSP
build/cons32-dsp check build/ECHO.DSP
build/cons32-dsp disasm build/ECHO.DSP -o build/echo-roundtrip.asm
build/cons32-dsp profile build/ECHO.DSP --schedule
make test-dsp-tools
```

Assembly also emits an address map at `OUTPUT.map`. Add `--map FILE` after
`-o OUTPUT` to choose another name. Map rows give the zero-based PC, byte offset
in the file, one-based source line, section, instruction word and decoded instruction.
Use distinct paths for sources, outputs and maps. Disassembly defaults to standard
output. Reassembling the output recovers the original binary, including parameter
defaults, unused zero words and every wave sample. Comments are source-only.

All binary commands validate the complete image before reporting results.
A malformed source or image exits with status 1. An unrecognized command exits
with status 2. Diagnostics identify an invalid instruction by PC and, during assembly,
the original source line. The tests include the [SID instruction vector](../../spec/isa/synth-dsp-v1.md#sid-style-instrument)
and an independently computed C32D checksum.

## Write an instrument

[The tone example](examples/tone.asm) uses revision 1. It starts a 440 Hz saw
on the first of four contexts. The phase increment is 440 × 2²⁴ / 44,100 rounded
down to an integer. The Q1.15 gain is 8192, or one quarter. The remaining
contexts start with zero parameters and are audible only if software supplies
their own settings.

```text
.version 1
.patch 0x544f4e01
.voices 4
.param 0, 167391
.param 1, 8192

.voice
    LOAD  R1, 0
    PARAM R2, 0
    ADD   R1, R1, R2
    STORE R1, 0
    ASR   R2, R1, 8
    PARAM R3, 1
    MUL   R2, R2, R3
    LEFT  R2
    RIGHT R2
```

Use one instruction or directive per line. Commas separate operands and whitespace
separates the mnemonic from its first operand. Names and register numbers are
case-insensitive. `#` or `;` starts a comment. Use decimal integers or hexadecimal
integers with a `0x` prefix. Lines may contain up to 1,023 bytes before the newline.
The assembly is straight-line DSP code. There are no branch targets or implicit NOPs.
The [ISA](../../spec/isa/synth-dsp-v1.md#encoding) and
[revision 2 additions](../../spec/devices/synth-dsp-v2.md#additional-instructions)
give each mnemonic and the order of its operands.

| Directive | Meaning |
| --- | --- |
| `.version 1` or `.version 2` | Select the image format and instruction set. Declare this before any `.wave` |
| `.patch ID` | Nonzero unsigned 32-bit identifier for the parameter layout |
| `.voices V` | Multiple of four from 4 through 32 |
| `.param index, value` | Absolute parameter word 0–255. Values range from −8,388,608 through 16,777,215 and are stored in the low 24 bits |
| `.wave index, value` | Signed sample −32,768 through 32,767. Absolute index 0–511 in revision 1 or 0–8,191 in revision 2 |
| `.voice` | One to 256 instructions executed by every voice |
| `.control` | Optional revision 2 stream before the voices |
| `.fx` | Optional revision 2 stereo return after the voices |

Place all metadata before the code. Each index can have only one initializer.
Unspecified values default to zero. Define sections once in the order shown.
Each declared global stream must contain a positive multiple of four instructions.
Store a wave at bank `b`, slot `i` with absolute index `512*b + i`.

Voice state and parameter addresses use a local record. Its size is the greatest
power of two at most 256/V. For example, with four voices `.param 65, 8192`
sets local parameter 1 of voice 1. Control and FX parameters use absolute indices
and each global lane has 16 state words. The single operand of `FSET` or `FMAC`
is `64 * parameter + state`. Thus `FMAC 194` reads parameter 3 and state 2.
The assembler expects the computed integer.

A new accumulation begins with SETACC, WSET or FSET. The validator checks the
width independently in each global lane. It rejects mixed widths without a new
start and two DWRITE instructions aimed at the same delay offset in one frame.
It also checks section permissions, reserved fields, local record bounds, padding,
lengths, the [image header and CRC](../../spec/abi/synth-dsp-v1.md#image-format)
and the complete schedule.

## Read a profile

The fixed schedule executes every configured slot, even on silent voices. A successful
frame has the same issue count and high-water mark. Handoff clocks count against
the 1,280-clock limit and are excluded from the hardware COST register. The timing-only
voice ceiling assumes the same instruction lengths. A larger voice count may shrink
the available records and require a new layout.

[The echo example](examples/echo.asm) uses one control lane to broadcast gain and
two FX lanes to store and read stereo samples with a 250 ms delay. It starts with
24 silent priming ticks to clear the delay memory. Every frame then uses 76 issues
and 16 handoff clocks. The 1,188 unused clocks are available for more processing.
Each voice row gives its first and last issue clock within a sample and its step
of four. Add `--schedule` to list each issue by clock, section, voice or lane, PC
and instruction. Clock 80 begins the first section. PC is the address in the image,
so the control section can appear before PC zero in execution order.
