<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBPP v1 · Pixel program builder

**Guest ABI · 13 December 2026.** LIBPP is an optional CPU-side
assembler for the [pixel processor](../graphics/pixel-processor-v1.md).
It produces instruction pairs in caller storage. A game can build code
once at startup or ship the same words as an asset. [CORE](libgfxcore-pp-v1.md)
creates programs, binds inputs and records draws. A direct G2 caller can
pack the words into its own descriptor slots.

## Interface

The `<cons32_pp.h>` includes `<cons32_device.h>`. It requires
no graphics context, device access, heap or global workspace. Each numeric
operand is a zero-based index or an unsigned immediate. The two arguments
of `pp_emit` are the FETCH and ALU halves of one instruction.

```c
typedef struct {
    uint32_t words[512];
    uint32_t pairs;
    Cons32DeviceStatus status;
} PPProgram;

void pp_begin(PPProgram *p);
void pp_emit(PPProgram *p, uint32_t fetch, uint32_t alu);
Cons32DeviceStatus pp_end(PPProgram *p);

uint32_t pp_nop(void);
uint32_t pp_repeat(uint32_t count);
uint32_t pp_endrep(void);
void pp_emit_r(PPProgram *p, uint32_t fetch, uint32_t op, uint32_t rd, uint32_t ra, uint32_t rb);
void pp_emit_i(PPProgram *p, uint32_t fetch, uint32_t op, uint32_t rd, uint32_t ra, uint32_t imm);
void pp_emit_out(PPProgram *p, uint32_t fetch, uint32_t ra);
void pp_result(PPProgram *p, uint32_t ra);
uint32_t pp_dst(uint32_t rd);
uint32_t pp_tex_lin(uint32_t rd, uint32_t s);
uint32_t pp_tex_aff(uint32_t rd, uint32_t s);
uint32_t pp_tex_reg(uint32_t rd, uint32_t s, uint32_t ru, uint32_t rv);
uint32_t pp_tile_lin(uint32_t rd, uint32_t s, uint32_t map);
uint32_t pp_tile_aff(uint32_t rd, uint32_t s, uint32_t map);
uint32_t pp_spr_lin(uint32_t rd, uint32_t s);
uint32_t pp_spr_aff(uint32_t rd, uint32_t s);
uint32_t pp_alu_r(uint32_t op, uint32_t rd, uint32_t ra, uint32_t rb);
uint32_t pp_alu_i(uint32_t op, uint32_t rd, uint32_t ra, uint32_t imm);
uint32_t pp_key(uint32_t ra, uint32_t imm);
uint32_t pp_out(uint32_t ra);

#define PP_ADD   0x01u
#define PP_SUB   0x02u
#define PP_AND   0x03u
#define PP_OR    0x04u
#define PP_XOR   0x05u
#define PP_SHL   0x06u
#define PP_SHR   0x07u
#define PP_SAR   0x08u
#define PP_MUL16 0x09u
#define PP_MIN   0x0au
#define PP_MAX   0x0bu
#define PP_SEL   0x0cu
#define PP_CMPEQ 0x0du
#define PP_CMPLT 0x0eu
#define PP_CMPGE 0x0fu
#define PP_KEY   0x10u
#define PP_BANK  0x11u
#define PP_REMAP 0x12u
#define PP_LDI   0x13u
#define PP_LDU   0x14u
#define PP_LDX   0x15u
#define PP_LDY   0x16u
```

### Construction

Supply a valid writable, word-aligned builder. It occupies 2,056 bytes. Rebuild callers that allocate it.
Begin resets the count to zero and status to OK. Emit validates the encoded
pair and appends FETCH then ALU. The first error sticks until begin.
An invalid pair gives INVALID. Pair 257 gives NO_SPACE without
touching adjacent storage. Further emits after failure have no effect.
End rejects empty programs, unmatched or empty loops, a third level of
nesting and a misplaced RESULT. It returns the accumulated status.
End does not append an instruction. Consume only a successful result and
only the first `2 * pairs` words. Begin a new sequence before reusing the
builder. The unused tail has no defined contents.

Constructors return a single word. Reject out-of-range inputs **before**
shifting, returning `0xffffffffu` (invalid in both slots). Never silently
mask an operand. Emit also accepts hand-encoded words and applies the same
[static encoding checks](../graphics/pixel-processor-v1.md#validation).
CORE repeats those checks at program creation for any source of code.
Neither check executes per frame.

### Compact PP

Use `pp_emit_r` or `pp_emit_i` to encode ALU operands across both halves
of a pair. Both preserve the FETCH destination and coordinates, including
the high bits of R8 through R15. Use `pp_emit_out` for a predicated index
or `pp_result` for an unconditional numerical result. Single-word ALU
constructors accept R0 through R7 because their return value has no FETCH
half. The [compact PP contract](../graphics/pp-compute.md) defines the bits.

Emit `pp_repeat(n)` and `pp_endrep()` as the ALU half with a NOP fetch.
Each count is 1 through 256. Keep one final RESULT outside the loops.
For example, this program writes 256 plus the element coordinate.

```c
PPProgram p;
pp_begin(&p);
pp_emit_r(&p, 0, PP_LDX, 15, 0, 0);
pp_emit(&p, 0, pp_repeat(256));
pp_emit_i(&p, 0, PP_ADD, 15, 15, 1);
pp_emit(&p, 0, pp_endrep());
pp_result(&p, 15);
Cons32DeviceStatus status = pp_end(&p);
```

### Operands

- Registers R0–R15 take indices 0–15. Surfaces S0–S7 take indices 0–7. The map argument
  names the S binding for map RAM. Only TEX can use register coordinates.
  NOP is zero in either half. DST takes just a destination register.
- For [ALU operations](../graphics/pixel-processor-v1.md#alu-slot) ADD
  through BANK, use `pp_alu_r` for register b and `pp_alu_i` for immediate
  b (0–65535). CMPEQ through KEY require rd zero. `pp_key(a,k)` is
  `pp_alu_i(PP_KEY,0,a,k)`.
- REMAP, LDI and LDU require the immediate form. REMAP names T0–T3.
  LDI and LDU require ra zero. LDU names U0–U27. LDX and LDY take the
  register form with ra and rb zero. Use `pp_out(a)` for OUT. Other
  opcodes or unused nonzero operands are invalid in the general constructors.

The encoding is the [PP v1 word layout](../graphics/pixel-processor-v1.md#program-words).
FETCH takes effect before ALU in each pair. Register coordinates read the
old register values. Registers start at zero and the predicate starts set
for each group. KEY sets the predicate when its inputs differ. OUT writes
the low byte on active lanes with the predicate set. The last enabled OUT
wins. The assembler never inserts instructions, changes their order or
assumes that a program must write a pixel.

## Keyed texture

This setup helper takes a 4 or 8 bpp input TRAM view and creates a binding
for drawing at the target origin. It also works with the [converted title
strip](libtext-v1.md#a-glyph-strip-for-the-pixel-processor). A zero sample
keeps the pixel already in the band. The application owns both returned
handles and drops the binding first.

```c
Cons32DeviceStatus make_keyed(CoreContext ctx, CoreView texture,
                              CoreProgram *program, CoreBinding *binding)
{
    PPProgram p;
    CoreProgram code;
    CoreBinding effect;
    Cons32DeviceStatus status;
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(0, 0), pp_key(0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    status = pp_end(&p);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = core_bind(ctx, code, &effect);
    if (status != CONS32_DEVICE_OK) {
        core_drop_program(ctx, code);
        return status;
    }
    status = core_bind_surface(ctx, effect, 0, texture);
    if (status != CONS32_DEVICE_OK) {
        core_drop_binding(ctx, effect);
        core_drop_program(ctx, code);
        return status;
    }
    *program = code;
    *binding = effect;
    return CONS32_DEVICE_OK;
}
```

The exact output is `10000000 40080000 00000000 5c000000` in hexadecimal.
The two pairs cost two PP cycles per group. This setup runs once. Updating
a texture in place uses a LOAD and leaves the code intact.

## Flux tunnel

The [raw Flux renderer](../../examples/graphics/flux/v2.c) looks up angle
and depth, adds animation offsets and samples a texture. Build its seven
pairs as follows.

```c
Cons32DeviceStatus tunnel_program(PPProgram *p)
{
    pp_begin(p);
    pp_emit(p, pp_tex_lin(0, 1), pp_alu_i(PP_LDU, 2, 0, 0));
    pp_emit(p, pp_tex_lin(1, 2), pp_alu_r(PP_ADD, 0, 0, 2));
    pp_emit(p, pp_nop(), pp_alu_i(PP_SHR, 5, 1, 4));
    pp_emit(p, pp_nop(), pp_alu_i(PP_LDU, 3, 0, 1));
    pp_emit(p, pp_nop(), pp_alu_r(PP_ADD, 1, 1, 3));
    pp_emit(p, pp_tex_reg(4, 0, 0, 1), pp_alu_r(PP_BANK, 4, 4, 5));
    pp_emit(p, pp_nop(), pp_out(4));
    return pp_end(p);
}
```

Bind the wrapped 4 bpp texture to S0 and the two 8 bpp fields to S1 and
S2. Update U0 and U1 with `core_bind_uniform` before drawing the 640 × 352
viewport. The REG fetch doubles the charge for the whole program to 14 PP
cycles per group. The fields alone require 450,560 input bytes. Check
capacity before choosing this effect.

## Acceptance tests

- Compare all 14 tunnel words with Flux and all four keyed words with the
  literal vector. Check both with the hardware model's
  [program validator](../../hardware/devices/gfx2_program.c) and compare
  pixels with raw submissions on the same inputs.
- Round-trip each legal FETCH and ALU form. Exercise R7, R8 and R15.
  Reject R16, U28, T4, immediate 65536, nonzero reserved fields and REG
  on TILE or SPR. Reject R8 in the single-word ALU constructors.
- Exercise 0, 1, 8, 9, 16, 17, 256 and 257 pairs with guard words around the builder.
  Verify first-error retention, fresh begin after failure and independence
  of two interleaved builders. Verify no MMIO or allocations during assembly.
- Compare [LIBSCENE](libscene-v2.md#custom-pixel-programs) built-ins against
  equivalent custom programs. Change one uniform for 120 frames and check
  that no frame rebuilds the program.

## Numerical surface loads

Call pp_load_le(p, rd, s, x, y, tmp, bits) to read 16 or 32 little-endian
bits into rd, zero extended. Bind s as an 8 bpp texture. The registers
rd, x, y and tmp must all be distinct. The builder preserves both byte
coordinates and the predicate. It consumes tmp and emits four or ten
pairs using REG byte samples. Each byte follows the usual texture bounds
and wrapping rules. The helper adds no opcode or capability requirement.

For compact capability bit 4, wrap a LIN, AFF or REG TEX with
`pp_numeric(tex, type)`. Types PP_TEX8, PP_TEX8S, PP_TEX16, PP_TEX16S
and PP_TEX32 use byte coordinates. For example, with x in R1 and y in R2,
`pp_emit_i(p, pp_numeric(pp_tex_reg(3, 0, 1, 2), PP_TEX16S), PP_ADD, 3, 3, 1)`
adds one to a sign-extended little-endian sample. Bind managed 8 bpp storage.
Incomplete elements yield zero, even on wrapping surfaces. Keep fallback
elements inside the row or guard the first coordinate for equivalent results.

## Packed integer macros

`pp_packed(p, op, bits, rd, a, b)` takes PP_ADD or PP_SUB. Choose 4, 8,
16 or 32 bits and registers R0 through R11. The destination may alias either
operand. Reserve R12 through R15. Fields start at bit zero and wrap independently
modulo 2^bits for signed and unsigned data. There is no predicate update.
Allow eleven scalar pairs, or one for 32 bits. Invalid arguments poison
the builder. The macro uses the existing ALU and consumes no new opcode.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
