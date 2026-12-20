/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* MOVEW and FILLW that fault on a trapped device page, finished in the kernel (ADR 0076), so the
 * graphics libraries' block moves into the upload window, the slot windows and the glyph map run
 * unchanged in a protected program at one exit a block rather than one a word.
 *
 * In user mode a data fault inside a MOVEW chunk commits the units before the failing one, so the
 * operands `dst src n` address it; a fill replays its chunk, which stores the same values again
 * (native v6, Block progress and faults). The kernel performs the remaining units in order, each
 * device word through the driver owning it and each RAM word through the process's tables, and
 * replaces the operands with 0, as a successful block does. At most UNITS_PER_EXIT units are done
 * in one exit; the rest are left in the operands and the block is retried at PC, which faults
 * again. A driver's or a page's refusal ends the program, as a single access's does. Byte blocks
 * into devices are not emulated. */

#define OP_MOVEW 0x3Eu
#define OP_FILLW 0x40u
#define BACKWARDS 0x80000000u
#define BLOCK_BYTES 2u /* a block opcode takes no operand: its slot is two bytes */
#define UNITS_PER_EXIT 4096u

static bool word_in(PProcess *process, uint32_t va, uint32_t *value)
{
    const PDriver *driver = protected_driver_of(va);

    if (driver != NULL) {
        return driver->load(process, va, value);
    }
    return user_copy_in(value, va, 4u) == 0;
}

static bool word_out(PProcess *process, uint32_t va, uint32_t value)
{
    const PDriver *driver = protected_driver_of(va);

    if (driver != NULL) {
        return driver->store(process, va, value);
    }
    return user_copy_out(va, &value, 4u) == 0;
}

/* Whether a MOVEW runs backwards: bit 31 of the count, or a destination inside the source range
 * and above it, which the CPU decides at the block's first dispatch. */
static bool runs_backwards(uint32_t dst, uint32_t src, uint32_t n)
{
    uint32_t units = n & ~BACKWARDS;

    return (n & BACKWARDS) != 0 || (dst > src && (dst - src) / 4u < units);
}

/* The block opcode at the frame PC has faulted on a device page. Returns true when it was a word
 * block whose units remaining up to UNITS_PER_EXIT the drivers and pages allowed. */
bool protected_block(PProcess *process, uint32_t opcode)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t *ops;
    uint32_t dst;
    uint32_t src;
    uint32_t units;
    uint32_t done = 0;
    uint32_t value;
    bool backwards;

    if ((opcode != OP_MOVEW && opcode != OP_FILLW) || count < 3u) {
        return false;
    }
    ops = &frame[PFRAME_OPERANDS + count - 3u];
    dst = ops[0];
    src = ops[1];
    backwards = opcode == OP_MOVEW && runs_backwards(dst, src, ops[2]);
    units = ops[2] & ~BACKWARDS;
    if (units == 0 || (dst & 3u) != 0 || (opcode == OP_MOVEW && (src & 3u) != 0) ||
        (opcode == OP_FILLW && (ops[2] & BACKWARDS) != 0)) {
        return false;
    }
    while (units != 0 && done < UNITS_PER_EXIT) {
        uint32_t at = backwards ? 4u * (units - 1u) : 0u;

        value = src;
        if ((opcode == OP_MOVEW && !word_in(process, src + at, &value)) || !word_out(process, dst + at, value)) {
            return false;
        }
        if (!backwards) {
            dst += 4u;
            src += opcode == OP_MOVEW ? 4u : 0u;
        }
        units--;
        done++;
    }
    if (units != 0) {
        ops[0] = dst;
        ops[1] = src;
        ops[2] = units | (backwards ? BACKWARDS : 0u);
        return true; /* retried at PC */
    }
    frame[PFRAME_COUNT] = count - 2u;
    ops[0] = 0;
    frame[PFRAME_PC] += BLOCK_BYTES;
    frame[PFRAME_NPC] = frame[PFRAME_PC];
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
