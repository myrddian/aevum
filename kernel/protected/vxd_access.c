/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* A narrow read selects a lane of one driver read. Only storage windows
 * and the ordinary sound filter controls support a partial update. Never
 * merge a byte into a command register, an upload port or a pop FIFO. */
static bool partial_store(uint32_t word)
{
    return (word >= 0xF0059000u && word < 0xF005A000u) || protected_legacy(word) != NULL ||
           (word >= 0xF0050000u && word < 0xF0051000u) ||
           (word >= 0xF0252000u && word < 0xF0252400u) ||
           (word >= 0xF0254000u && word < 0xF025C000u) ||
           (word >= 0xF0260000u && word < 0xF0265000u) ||
           (word >= 0xF02A0000u && word < 0xF02AC000u) ||
           (word >= 0xF02B0000u && word < 0xF02B8000u) ||
           word == 0xF005B010u || word == 0xF005B014u;
}

bool protected_read(PProcess *process, uint32_t va, uint32_t width, uint32_t *value)
{
    const PDriver *driver = protected_driver_of(va);
    uint32_t word;

    if ((va & (width - 1u)) != 0) {
        return false;
    }
    if (driver == NULL) {
        *value = 0;
        return user_copy_in(value, va, width) == 0;
    }
    if (!driver->load(process, va & ~3u, &word)) {
        return false;
    }
    *value = (word >> (8u * (va & 3u))) & (UINT32_MAX >> (32u - width * 8u));
    return true;
}

bool protected_write(PProcess *process, uint32_t va, uint32_t width, uint32_t value)
{
    const PDriver *driver = protected_driver_of(va);
    uint32_t word = va & ~3u;
    uint32_t shift = (va & 3u) * 8u;
    uint32_t mask;
    uint32_t before;
    bool ok;

    if ((va & (width - 1u)) != 0) {
        return false;
    }
    if (driver == NULL) {
        return user_copy_out(va, &value, width) == 0;
    }
    if (width == 4u) {
        return driver->store(process, va, value);
    }
    if (!partial_store(word)) {
        return false;
    }
    mask = (width == 1u ? 255u : 65535u) << shift;
    kernel_lock();
    ok = driver->load(process, word, &before) &&
         driver->store(process, word, (before & ~mask) | ((value << shift) & mask));
    kernel_unlock();
    return ok;
}

/* Aligned words use one driver lookup on the exit vector. Never send
 * these operands through the general user-copy path on the exit stack. */
bool protected_word(PProcess *process, uint32_t op)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t va = frame[PFRAME_FAULT_ADDRESS];
    const PDriver *driver = protected_driver_of(va);
    bool store = op == 0x0Du;
    uint32_t *top;

    if (!driver || (va & 3u) || count < (store ? 2u : 1u) ||
        store != ((process->status & MMU_STATUS_WRITE) != 0)) {
        return false;
    }
    top = &frame[PFRAME_OPERANDS + count - 1u];
    if (*top != va) {
        return false;
    }
    if (store ? !driver->store(process, va, top[-1]) : !driver->load(process, va, top)) {
        process->rejected = true;
        return false;
    }
    if (store) {
        frame[PFRAME_COUNT] = count - 2u;
    }
    process->reply_pc = frame[PFRAME_NPC];
    frame[PFRAME_PC] = frame[PFRAME_NPC];
    protected_stats.devices++;
    return true;
}

/* LOADH reads the aligned word. For a byte access the reported address
 * can be the aligned bus address. TOS retains the actual lane. */
bool protected_scalar(PProcess *process, uint32_t op)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t *ops = &frame[PFRAME_OPERANDS];
    uint32_t bytes = op <= 0x0Du ? 4u : op < 0x1Bu ? 1u : 2u;
    bool store = op == 0x0Du || op == 0x1Au || op == 0x1Du;
    uint32_t va;
    uint32_t value;

    if ((op != 0x0Cu && op != 0x0Du && (op < 0x18u || op > 0x1Du)) || count < (store ? 2u : 1u)) {
        return false;
    }
    va = ops[count - 1u];
    if ((va & ~3u) != (frame[PFRAME_FAULT_ADDRESS] & ~3u) ||
        store != ((process->status & MMU_STATUS_WRITE) != 0)) {
        return false;
    }
    if (store) {
        if (!protected_write(process, va, bytes, ops[count - 2u])) {
            return false;
        }
        frame[PFRAME_COUNT] = count - 2u;
    } else {
        if (!protected_read(process, va, bytes, &value)) {
            return false;
        }
        if (op == 0x19u || op == 0x1Cu) {
            uint32_t sign = 1u << (8u * bytes - 1u);
            value = (value ^ sign) - sign;
        }
        ops[count - 1u] = value;
    }
    /* The compiler samples the reply immediately after the access.
     * Only an accepted access can reach the sample. */
    process->reply_pc = frame[PFRAME_NPC];
    frame[PFRAME_PC] = frame[PFRAME_NPC];
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
