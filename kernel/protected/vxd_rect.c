/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* A device fault is delivered before the physical access. The CPU has
 * validated both spans and ruled out overlap. Only RAM writes can have
 * completed in this chunk, so retry it from its last descriptor. */
enum { DST, SRC, PITCH, SRC_PITCH, WIDTH, ROWS, COLUMN, KEY, WORDS };
#define MOVER 0x46u
#define FILLR 0x47u
#define MOVEK 0x48u

static uint32_t unit_size(const uint32_t *d, uint32_t opcode)
{
    uint32_t bits = d[DST] | d[PITCH] | d[WIDTH] | d[COLUMN];

    if (opcode == MOVER) {
        bits |= d[SRC] | d[SRC_PITCH];
    }
    return opcode == MOVEK || (bits & 3u) ? 1u : 4u;
}

static void advance(uint32_t *d, uint32_t op, uint32_t size)
{
    d[DST] += size;
    if (op != FILLR) {
        d[SRC] += size;
    }
    d[COLUMN] += size;
    if (d[COLUMN] == d[WIDTH]) {
        d[COLUMN] = 0;
        d[ROWS]--;
        d[DST] += d[PITCH] - d[WIDTH];
        if (op != FILLR) {
            d[SRC] += d[SRC_PITCH] - d[WIDTH];
        }
    }
}

static bool transfer(PProcess *process, uint32_t *d, uint32_t op, uint32_t size)
{
    uint32_t value = (d[SRC] & 255u) * 0x01010101u;

    if (op != FILLR && !protected_read(process, d[SRC], size, &value)) {
        return false;
    }
    if ((op != MOVEK || value != (d[KEY] & 255u)) &&
        !protected_write(process, d[DST], size, value)) {
        return false;
    }
    advance(d, op, size);
    return true;
}

/* Word 1 is the colour for FILLR. The final chunk leaves the descriptor
 * untouched, and only the result operand says the operation completed. */
static bool checkpoint(uint32_t address, const uint32_t *d, uint32_t op)
{
    return user_copy_out(address, d, op == FILLR ? 4u : 8u) == 0 &&
           user_copy_out(address + 20u, &d[ROWS], 8u) == 0;
}

bool protected_rectangle(PProcess *process, uint32_t op)
{
    uint32_t *frame = process->frame;
    uint32_t d[WORDS];
    uint32_t *top;
    uint32_t size;
    uint32_t budget;

    if (op < MOVER || op > MOVEK || !frame[PFRAME_COUNT]) {
        return false;
    }
    top = &frame[PFRAME_OPERANDS + frame[PFRAME_COUNT] - 1u];
    if ((*top & 3u) || user_copy_in(d, *top, sizeof d) != 0 ||
        d[ROWS] == 0 || d[COLUMN] >= d[WIDTH]) {
        return false;
    }
    size = unit_size(d, op);
    budget = op == MOVEK ? 16u : 8u;
    for (uint32_t done = 0; done < 4096u;) {
        uint32_t rows = d[ROWS];
        uint32_t max_rows = budget == 16u ? 2u : 8u;

        for (uint32_t i = 0; i < budget && (op != MOVEK || rows - d[ROWS] < max_rows);) {
            uint32_t available = (d[WIDTH] - d[COLUMN]) / size;
            uint32_t run = available < budget - i ? available : budget - i;
            int32_t moved = op == MOVEK ? 0 : protected_row(process, d[DST], d[SRC], run, size, op == FILLR);

            if (moved < 0) {
                return false;
            }
            if (!moved) {
                if (!transfer(process, d, op, size)) {
                    return false;
                }
                moved = 1;
            } else {
                advance(d, op, size * moved);
            }
            done += moved;
            i += moved;
            if (d[ROWS] == 0) {
                *top = 0;
                frame[PFRAME_PC] += 2u;
                frame[PFRAME_NPC] = frame[PFRAME_PC];
                return true;
            }
        }
        if (!checkpoint(*top, d, op)) {
            return false;
        }
        budget = op == MOVEK ? 64u : 32u;
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
