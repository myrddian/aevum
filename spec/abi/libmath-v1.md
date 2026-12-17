<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBMATH v1 · Byte lookup tables for the CPU and pixel processor

A `MathTable` is an array of 256 bytes in caller storage. Use a built-in
function, load your own bytes or sample a function at setup. The CPU can
look up the result directly. The four-lane PP can use the same data through
its existing [REMAP instruction](../graphics/pixel-processor-v1.md).
Each binding can use up to four independent tables, T0–T3.

Run `run lutlight` at the V2 shell. Space pauses and resumes the moving
light, Q returns to the shell. The [guest source](../../examples/graphics/lutlight/main.c)
shows how to update a light without uploading the geometry again.

## Linking

For C or HolyC32 include [cons32_math.h](../../compiler/runtime/include/cons32_math.h)
and link `build/libmath.o` with the normal runtime. The V2 system image
installs the object at `/SYS/LIB/LIBMATH.O` and the headers in `/SYS/INCLUDE`.
CPU use requires no graphics claim. Include
[cons32_math_pp.h](../../compiler/runtime/include/cons32_math_pp.h) for PP
helpers and link [LIBPP.O](libpp-v1.md), [LIBGFXCORE.O](libgfxcore-pp-v1.md)
and LIBG2DRV.O as well.

The [host generator](../../system/libmath/generate.py) bakes 5 KiB of data
into the library at build time. Guest operations use integer arithmetic.
The programmer explicitly selects a table and its encoding. The compiler
expands the lookup macros as ordinary C expressions. It does not rewrite
arbitrary arithmetic or change the precision of existing programs.

## Using the same function on both processors

One turn is 256 steps. The CPU helpers return signed amplitudes scaled by
127. Both take the sine table, with cosine a quarter turn ahead.

```c
MathTable wave;
math_generate(&wave, MATH_SIN);
int32_t dx = math_cos127(&wave, angle);
int32_t dy = math_sin127(&wave, angle);
```

Combine two byte functions into a single lookup. This example first evaluates
the sine table, then applies a contrast curve to the unsigned result.

```c
MathTable curve;
math_generate(&curve, MATH_SMOOTHSTEP);
math_compose(&wave, &wave, &curve);
uint32_t shade = math_lookup(&wave, angle);
```

For a PP draw with a phase texture on S0, the sample is available in the
same pair as the lookup. After creating the CORE program and binding from
these words, call `math_bind(ctx, binding, 0, &wave)` before recording the draw.
Check the builder, binding and draw status as in LUTLIGHT.

```c
PPProgram p;
pp_begin(&p);
pp_emit(&p, pp_tex_lin(0, 0), math_remap(0, 0, 0));
pp_emit(&p, pp_nop(), pp_out(0));
```

`math_remap(rd, ra, slot)` constructs the ALU word and delegates operand
checks to LIBPP. `math_bind` copies the table via `core_bind_remap` and
returns its status. The caller can immediately reuse the source storage.
Rebind after changing a table. Recorded draws retain their captured version.
Larger tables can use a managed 8 bpp surface with TEX.REG. A 256 × 256 view
can address 65,536 bytes with the low index byte as x and the high byte as y.
That path consumes a texture binding and uses the ordinary texture cache.

## Building and indexing tables

Status-returning builders return `CONS32_DEVICE_OK` on success. They reject
null required pointers, unknown kinds, wrong byte counts or out-of-range
alpha with `CONS32_DEVICE_INVALID` and leave the destination unchanged.
Callers supply valid, sufficiently large storage.

| Operation | Contract |
| --- | --- |
| `math_generate(out, kind)` | Copy one standard table. Kinds are numbered from zero through `MATH_COUNT - 1`. |
| `math_load(out, bytes, count)` | Copy exactly 256 bytes. Overlap is allowed. |
| `math_build(out, sample, context)` | Call `sample(i, context)` once per index in increasing order. Clamp signed results to 0–255. The context may be null. Publish after the final sample. |
| `math_compose(out, first, second)` | Set each entry to `second[first[i]]`. Any or all three tables may alias. |
| `math_blend4(out, alpha)` | Round `(fg × alpha + bg × (255 − alpha)) / 255` to a nibble. Alpha ranges from 0 to 255. The high nibble holds foreground, the low holds background. |
| `math_diffuse(out, normals, light)` | For 256 signed XYZ normals, quantize each dot product with the light from [0, 127²] to [0, 255]. A unit vector has length 127. Supply distinct output storage. |

`math_lookup(table, i)` uses the low eight bits of i and returns the raw
unsigned byte. `math_pack4(x, y)` puts the low four bits of x in the high
nibble and those of y in the low nibble. Both evaluate each argument once.
`math_quantize(value, low, high)` clamps and linearly maps a signed 32-bit
interval to 0–255, rounding ties upward. It returns zero for low ≥ high.
It supports the full signed range without requiring a 64-bit guest type.

## Standard encodings

Use the `MATH_` prefix for all names below. Let i be the unsigned index,
u = i/255, a = 2πi/256, and z = (i − 128)/16. Round generated samples to
nearest, ties to even. For signed outputs with a bias, round before adding
the bias. Composition passes the encoded byte directly to the next table.

| Kind | Stored result |
| --- | --- |
| SIN, COS | 128 + 127 × sin(a) or cos(a) |
| TAN | Packed half-turn table described below |
| ATAN2 | atan2(y, x) in turns × 256, wrapped to a byte. The origin returns zero. |
| LENGTH | 16 × √(x² + y²) |
| I4_PRODUCT | x × y + `MATH_I4_BIAS` (56) |
| RECIPROCAL, RSQRT | 255 / max(1, i) or 255 / √max(1, i) |
| SQRT, SQUARE | 255 × √u or 255 × u² |
| LOG2, EXP2 | 255 × log₂(i + 1) / 8 or 2^(8u) − 1 |
| POW | 255 × (high nibble / 15)^(low nibble / 4), unsigned nibbles with 0⁰ = 1 |
| SMOOTHSTEP | 255 × u² × (3 − 2u) |
| GAMMA22 | 255 × u^(1/2.2) |
| SIGMOID | 255 / (1 + exp(−z)) |
| TANH | 128 + 127 × tanh(z) |
| GELU | 128 + 16 × z × (1 + erf(z/√2)) / 2 |
| FOG | 255 × exp(−4u), the fraction of the original colour retained |
| PAN | 255 × sin(πu/2). Use index 255 − i for the other channel. |

ATAN2, LENGTH and I4_PRODUCT interpret x and y as signed two's-complement
nibbles in the range −8 to 7. For a dot product of N terms, subtract
`N * MATH_I4_BIAS` once from the sum or fold it into the neuron bias.

Tangent repeats after 128 steps. At j = i & 127, combine the low byte at j
with the high byte at j + 128, then subtract 32768. `math_tan512` returns
that signed result, scaled by 512. At either pole it returns `MATH_TAN_POLE`
(−32768). A PP program needs two REMAPs and integer reconstruction for that
value. One REMAP returns only one byte of the packed table.

## Q15 multiply and accumulate

`math_q15_mac(acc, a, b)` treats three signed 16-bit arguments as Q1.15.
Compute acc × 32768 + a × b exactly in signed 32 bits. Divide by 32768,
round to nearest with ties away from zero, then clamp to −32768 through
32767. Passing zero for acc gives fractional multiplication. This CPU helper
uses integer arithmetic. Signed I4 tables retain two's complement encoding.

## Verification

`make test-libmath` checks the installed library and headers, runs a CPU-only
guest, checks 4,096 output bytes on V2 across all four table slots and
exercises the moving light, pause, resume and return to the shell.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
