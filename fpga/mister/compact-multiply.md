<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact MiSTer build 62 with wide multiply

This build adds the [wide multiply instructions](../../spec/isa/native-v6.md#wide-multiply)
to [61b](compact-audio.md). Both RTL implementations, the reference CPU,
the Odin model, the assembler, the native instruction tools and the C compiler
use the same encodings. The control store appends five handler words and
assigns three formerly custom dispatch entries. Use the matching
`native-stack-v6.c32u`. Earlier CPUs reject selectors 14 and 15.

The [compact ALU](../processor/compact/cons32_alu.sv) uses one signed
32 × 32 product with three fixed slices and the original 32-bit writeback.
There is no product latch, second write port, new clock or private connection.
`MUL` still returns bits 31 through 0. `MULH` returns bits 63 through 32.
`MULQ16` returns bits 47 through 16 with no saturation or rounding bias.
Each takes one resident handler clock. `MULW` returns the low word below the
high word on the stack in three clocks. All counts exclude fetch and stack
memory waits. Interrupts observe the normal native boundary.

The C builtins are `__builtin_mulh` and `__builtin_mulq16`. Defining
`CONS32_WIDE_MUL` enables the high-half instruction in the affine product
helper. The default remains compatible with earlier guest binaries.
Neither the compiler nor the CPU changes division or variable shifts.

## Full board fit

The same 5CSEBA6U23I7, Quartus Prime Lite 23.1std.1, standard fit, seed 8
and clock constraints apply to both builds. The 64 MHz audio DSP, twelve
GUS channels, single PP and original blitter are unchanged. The hierarchy
entries include their children. Board totals reflect changes in packing
throughout the design.

| Resource | 61b | 62 |
| --- | ---: | ---: |
| ALU required ALMs | 349.4 | 404.9 |
| ALU hardware DSPs | 2 | 3 |
| CPU required ALMs | 2,959.7 | 3,023.1 |
| Board required ALMs | 31,392 | 31,411 |
| Board placed ALMs | 34,822 | 34,762 |
| Board registers | 29,378 | 29,373 |
| Board M10Ks | 458 | 458 |
| Board hardware DSPs | 62 | 62 |

The extra multiplier block inside the ALU is offset by one fewer DSP
block in the framework's `yc_out` hierarchy. Synthesis estimated 63 blocks.
The fitted board uses 62. No registers were added to the ALU.

| Worst board slack in ns | 61b | 62 |
| --- | ---: | ---: |
| Setup | +0.132 | +0.174 |
| Hold | +0.101 | +0.095 |
| Recovery | +3.156 | +3.440 |
| Removal | +0.423 | +0.434 |
| Minimum pulse width | +0.781 | +0.781 |

The slowest setup path through a CPU multiplier pin has +2.510 ns slack.
The tightest hold path through a multiplier pin has +1.685 ns. The
corresponding 61b values were +4.200 and +2.018 ns. Timing met every
constrained endpoint. The placement passed the 145-pin audit, device
isolation and all 408 SDRAM checks.

## Reproduction

Use the [compact board build](README.md) with `-CompactV2`. For worst
register paths inside the CPU, audio and blitter, plus paths through
the combinational multiplier pins, run the following after compilation.

```powershell
& (Join-Path (Split-Path $Quartus) "quartus_sta.exe") -t ./fpga/mister/report-units.tcl $Build
```

Inspect `output_files/units.tsv`, `violations.tsv`, `isolation.tsv`,
`sdram-pins.tsv`, `CONS32.fit.rpt` and the multicorner summary in
`CONS32.sta.rpt`. The same four inputs and 50 outputs remain unconstrained
as in 61b, with no unconstrained clocks.

`make test` and `sh fpga/test/test.sh` exercise the compiler, instruction
decoding, arithmetic flags and packed execution. The RTL regression includes
20 arithmetic cases with varying bus waits and three underflow cases.
The [guest probe](../test/compact/probe.c) checks negative products and
fractional truncation alongside the graphics and audio checks. Run
`sh fpga/test/compact/test.sh` with the [guest files](compact-audio.md#reproduce)
built. The smoke test uses shorter initial RAM clears. No live hardware test
is implied by the fit or the simulated shell boot.
