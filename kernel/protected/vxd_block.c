/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* Moves arrive with exact residual operands. Fills replay identical RAM
 * writes up to the first device unit. OUTW always holds its destination. */
#define BACKWARDS 0x80000000u
#define UNITS_PER_EXIT 4096u
#define MOVEW 0x3Eu
#define MOVEB 0x3Fu
#define FILLW 0x40u
#define FILLB 0x41u
#define OUTW 0x42u

bool protected_block(PProcess *process, uint32_t opcode)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t *ops;
    uint32_t dst, src, units;
    uint32_t done = 0;
    uint32_t width = opcode == MOVEB || opcode == FILLB ? 1u : 4u;
    bool move = opcode == MOVEW || opcode == MOVEB;
    bool fill = opcode == FILLW || opcode == FILLB;
    bool backwards;

    if ((!move && !fill && opcode != OUTW) || count < 3u) {
        return false;
    }
    ops = &frame[PFRAME_OPERANDS + count - 3u];
    dst = ops[0];
    src = ops[1];
    units = ops[2] & ~BACKWARDS;
    backwards = move && ((ops[2] & BACKWARDS) || (dst > src && (dst - src) / width < units));
    if (units == 0 || (!move && (ops[2] & BACKWARDS)) ||
        (opcode == OUTW && protected_driver_of(dst) == NULL)) {
        return false;
    }
    while (units && done < UNITS_PER_EXIT) {
        uint32_t at = backwards ? width * (units - 1u) : 0u;
        uint32_t value = src;

        if ((opcode == OUTW && protected_driver_of(src) != NULL) ||
            (!fill && !protected_read(process, src + at, width, &value)) ||
            !protected_write(process, dst + at, width, value)) {
            return false;
        }
        if (!backwards) {
            if (opcode != OUTW) {
                dst += width;
            }
            if (!fill) {
                src += width;
            }
        }
        units--;
        done++;
    }
    if (units != 0) {
        ops[0] = dst;
        ops[1] = src;
        ops[2] = units | (backwards ? BACKWARDS : 0u);
        return true;
    }
    frame[PFRAME_COUNT] = count - 2u;
    ops[0] = 0;
    frame[PFRAME_PC] += 2u;
    frame[PFRAME_NPC] = frame[PFRAME_PC];
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
