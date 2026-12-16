/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_PP_H
#define CONS32_PP_H

#include <cons32_device.h>

/* LIBPP, spec/abi/libpp-v1.md. A successful program occupies 2 * pairs words,
 * FETCH first. Emit remembers the first error until the next begin. */
typedef struct {
    uint32_t words[512];
    uint32_t pairs;
    Cons32DeviceStatus status;
} PPProgram;

void pp_begin(PPProgram *p);
void pp_emit(PPProgram *p, uint32_t fetch, uint32_t alu);
Cons32DeviceStatus pp_end(PPProgram *p);

/* Constructors return 0xffffffff on invalid operands. Emit also checks raw words. */
uint32_t pp_nop(void);
uint32_t pp_repeat(uint32_t count);
uint32_t pp_endrep(void);
void pp_emit_out(PPProgram *p, uint32_t fetch, uint32_t ra);
void pp_result(PPProgram *p, uint32_t ra);
void pp_emit_r(PPProgram *p, uint32_t fetch, uint32_t op, uint32_t rd, uint32_t ra, uint32_t rb);
void pp_emit_i(PPProgram *p, uint32_t fetch, uint32_t op, uint32_t rd, uint32_t ra, uint32_t imm);
uint32_t pp_dst(uint32_t rd);
uint32_t pp_tex_lin(uint32_t rd, uint32_t s);
uint32_t pp_tex_aff(uint32_t rd, uint32_t s);
uint32_t pp_tex_reg(uint32_t rd, uint32_t s, uint32_t ru, uint32_t rv);
#define PP_TEX8 0u
#define PP_TEX8S 1u
#define PP_TEX16 2u
#define PP_TEX16S 3u
#define PP_TEX32 4u
uint32_t pp_numeric(uint32_t tex, uint32_t type);
/* Packed wrapping addition or subtraction. Reserve R12..R15 as scratch. */
void pp_packed(PPProgram *p, uint32_t op, uint32_t bits, uint32_t rd, uint32_t a, uint32_t b);
/* Assemble a little-endian 16- or 32-bit sample from managed byte coordinates. */
void pp_load_le(PPProgram *p, uint32_t rd, uint32_t s, uint32_t x, uint32_t y,
                uint32_t tmp, uint32_t bits);
uint32_t pp_tile_lin(uint32_t rd, uint32_t s, uint32_t map);
uint32_t pp_tile_aff(uint32_t rd, uint32_t s, uint32_t map);
uint32_t pp_spr_lin(uint32_t rd, uint32_t s);
uint32_t pp_spr_aff(uint32_t rd, uint32_t s);
uint32_t pp_alu_r(uint32_t op, uint32_t rd, uint32_t ra, uint32_t rb);
uint32_t pp_alu_i(uint32_t op, uint32_t rd, uint32_t ra, uint32_t imm);
uint32_t pp_key(uint32_t ra, uint32_t imm);
uint32_t pp_out(uint32_t ra);

#define PP_ADD 0x01u
#define PP_SUB 0x02u
#define PP_AND 0x03u
#define PP_OR 0x04u
#define PP_XOR 0x05u
#define PP_SHL 0x06u
#define PP_SHR 0x07u
#define PP_SAR 0x08u
#define PP_MUL16 0x09u
#define PP_MIN 0x0au
#define PP_MAX 0x0bu
#define PP_SEL 0x0cu
#define PP_CMPEQ 0x0du
#define PP_CMPLT 0x0eu
#define PP_CMPGE 0x0fu
#define PP_KEY 0x10u
#define PP_BANK 0x11u
#define PP_REMAP 0x12u
#define PP_LDI 0x13u
#define PP_LDU 0x14u
#define PP_LDX 0x15u
#define PP_LDY 0x16u

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
