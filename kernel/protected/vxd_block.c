/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../gfx_device.h"
#include "../seq_internal.h"
#include "../timing.h"
#include <aevum_dsp.h>

/* Moves arrive with exact residual operands. Fills replay identical RAM
 * writes up to the first device unit. OUTW always holds its destination. */
#define BACKWARDS 0x80000000u
#define UNITS_PER_EXIT 4096u
#define MOVEW 0x3Eu
#define MOVEB 0x3Fu
#define FILLW 0x40u
#define FILLB 0x41u
#define OUTW 0x42u

/* Bulk transfer only within ordinary graphics storage or the upload
 * window. Never forward an unchecked user address to a native move.
 * Limit each locked segment to 256 bytes and one source page. */
static uint32_t storage_end(uint32_t dst, uint32_t op)
{
    if (!gfx_device_v2 && dst >= 0xF0250000u && dst < 0xF0252000u) {
        return 0xF0252000u;
    }
    const PDriver *storage = protected_legacy(dst);
    if (storage && (dst < 0xF0200000u || dst >= 0xF0260000u)) {
        return storage->base + storage->bytes;
    }
    if (op == MOVEW && dst >= 0xF0258000u && dst < 0xF025C000u) {
        return 0xF025C000u; /* display Copper banks, graphics owner only */
    }
    if (dst >= 0xF0260000u && dst < 0xF0265000u) {
        return 0xF0265000u;
    }
    if (op == MOVEW && dst >= 0xF0270000u && dst < 0xF0280000u) {
        return 0xF0280000u;
    }
    if (!machine_compact && dst >= 0xF02A0000u && dst < 0xF02AC000u) {
        return 0xF02AC000u;
    }
    if (!machine_compact && dst >= 0xF02B0000u && dst < 0xF02B8000u) {
        return 0xF02B8000u;
    }
    return 0;
}

static int32_t span(PProcess *process, uint32_t op, uint32_t dst, uint32_t src, uint32_t units)
{
    uint32_t end = storage_end(dst, op);
    uint32_t width = op == MOVEB || op == FILLB ? 1u : 4u;
    bool move = op == MOVEW || op == MOVEB;
    uint32_t bytes = units > 256u / width ? 256u : units * width;
    uint32_t room = PAGE_SIZE - (src & (PAGE_SIZE - 1u));
    uint32_t from = 0;
    uint32_t left = 0;

    if (!end || ((dst | (move ? src : 0)) & (width - 1u))) {
        return 0;
    }
    if (bytes > end - dst) {
        bytes = end - dst;
    }
    if (move && bytes > room) {
        bytes = room;
    }
    units = bytes / width;
    kernel_lock();
    if (move) {
        /* Screen scrolling copies between cells of the same readable
         * glyph map. Both ranges are bounded by the page and claim. */
        if (!machine_compact && op == MOVEW && dst >= 0xF02A0000u && dst < 0xF02AC000u &&
            src >= 0xF02A0000u && src < 0xF02AC000u) {
            from = src;
        } else {
            from = protected_translate(process, src, PTE_V | PTE_U);
        }
        if (!from) {
            kernel_unlock();
            return 0;
        }
    }
    if (graphics_owned(process->task) ||
        (dst >= 0xF0250000u && end == 0xF0252000u && SceneLessee() == TaskId())) {
        if (op == MOVEW) {
            left = __builtin_movew((volatile uint32_t *)dst, (uint32_t *)from, units);
        } else if (op == MOVEB) {
            left = __builtin_moveb((volatile uint8_t *)dst, (uint8_t *)from, units);
        } else if (op == FILLW) {
            left = __builtin_fillw((volatile uint32_t *)dst, src, units);
        } else {
            left = __builtin_fillb((volatile uint8_t *)dst, src, units);
        }
    }
    kernel_unlock();
    return left ? -1 : (int32_t)units;
}

/* The sound sample and DSP image ports advance internally, and the DSP
 * parameter port queues each word as one staged edit. Resolve
 * each source page under the lock and issue bounded batches. An absent
 * source takes the ordinary fault path. */
static int32_t sound_words(PProcess *p, uint32_t dst, uint32_t src, uint32_t words)
{
    uint32_t room = (PAGE_SIZE - (src & (PAGE_SIZE - 1u))) / 4u;
    uint32_t pa;
    uint32_t left;

    if ((dst != (uint32_t)AEVUM_SOUND_SRAM_DATA && dst != (uint32_t)AEVUM_DSP_IMAGE &&
         dst != (uint32_t)AEVUM_DSP_PARAM) || (src & 3u)) {
        return 0;
    }
    words = words > 32u ? 32u : words;
    words = words > room ? room : words;
    kernel_lock();
    pa = protected_translate(p, src, PTE_V | PTE_U);
    if (!pa || !sound_owned(p->task)) {
        kernel_unlock();
        return 0;
    }
    left = __builtin_outw((volatile uint32_t *)dst, (const uint32_t *)pa, words);
    kernel_unlock();
    return left ? -1 : (int32_t)words;
}

/* MOVER and FILLR use the same page and device bounds as linear
 * moves. The caller also clips to the current descriptor checkpoint. */
int32_t protected_row(PProcess *p, uint32_t dst, uint32_t src, uint32_t units, uint32_t width, bool fill)
{
    uint32_t op = fill ? (width == 1u ? FILLB : FILLW) : (width == 1u ? MOVEB : MOVEW);

    if (fill) {
        src = (src & 255u) * 0x01010101u;
    }
    return span(p, op, dst, src, units);
}

/* Read a bounded glyph or legacy tile run into one caller page.
 * Never coalesce registers or other memory with read side effects. */
static bool capture(PProcess *p, uint32_t *args, uint32_t count)
{
    uint32_t dst = args[0], src = args[1], n = args[2];
    uint32_t *frame = p->frame;
    uint32_t pa;

    if (!n || n > 128u || ((src | dst) & 3u) || src != frame[PFRAME_FAULT_ADDRESS] ||
        machine_compact ||
        (dst & (PAGE_SIZE - 1u)) > PAGE_SIZE - n * 4u || !graphics_owned(p->task)) {
        return false;
    }
    bool glyphs = src >= 0xF02A0000u && src <= 0xF02AC000u - n * 4u;
    bool tiles = src >= 0xF0200000u && src <= 0xF0240000u - n * 4u && protected_legacy(src);
    if (!glyphs && !tiles) {
        return false;
    }
    pa = protected_translate(p, dst, PTE_U | PTE_V | PTE_W);
    if (!pa) {
        return false;
    }
    if (__builtin_movew((uint32_t *)pa, (const uint32_t *)src, n)) {
        p->rejected = true;
        return false;
    }
    args[0] = 0;
    frame[PFRAME_COUNT] = count - 2u;
    frame[PFRAME_PC] += 2u;
    frame[PFRAME_NPC] = frame[PFRAME_PC];
    return true;
}

/* A single short write to graphics storage can finish on the exit
 * stack with interrupts off. Translate both pages of at most one 1 KiB upload
 * chunk before touching the device. A real bus error must never cause another attempt. */
bool protected_short_move(PProcess *p, uint32_t op)
{
    uint32_t *frame = p->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t *args;
    uint32_t dst, src, words, pa, end, first;
    uint32_t next = 0;

    if (count >= 3u && op == MOVEW && !(p->status & MMU_STATUS_WRITE)) {
        return capture(p, &frame[PFRAME_OPERANDS + count - 3u], count);
    }
    if (count < 3u || !(p->status & MMU_STATUS_WRITE)) {
        return false;
    }
    args = &frame[PFRAME_OPERANDS + count - 3u];
    dst = args[0];
    src = args[1];
    words = args[2];
    if (dst != frame[PFRAME_FAULT_ADDRESS] || !words || words > 256u || ((op == MOVEW ? src | dst : dst) & 3u)) {
        return false;
    }
    end = storage_end(dst, op);
    if (!end || end - dst < words * 4u) {
        return false;
    }
    first = words;
    pa = src;
    if (op == MOVEW && (src < 0xF02A0000u || src > 0xF02AC000u - words * 4u ||
                        dst < 0xF02A0000u || end != 0xF02AC000u)) {
        pa = protected_translate(p, src, PTE_V | PTE_U);
        if (!pa) {
            return false;
        }
        uint32_t room = (PAGE_SIZE - (src & (PAGE_SIZE - 1u))) / 4u;
        if (words > room) {
            first = room;
            next = protected_translate(p, src + first * 4u, PTE_V | PTE_U);
            if (!next) {
                return false;
            }
        }
    }
    if (graphics_owned(p->task) ||
        (dst >= 0xF0250000u && end == 0xF0252000u && SceneLessee() == TaskId())) {
        volatile uint32_t *target = (volatile uint32_t *)dst;

        uint32_t left = op == MOVEW ? __builtin_movew(target, (uint32_t *)pa, first) :
                                       __builtin_fillw(target, src, first);
        if (left ||
            (next && __builtin_movew(target + first, (uint32_t *)next, words - first))) {
            p->rejected = true;
            return false;
        }
    }
    args[0] = 0;
    frame[PFRAME_COUNT] = count - 2u;
    frame[PFRAME_PC] += 2u;
    frame[PFRAME_NPC] = frame[PFRAME_PC];
    return true;
}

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
        uint32_t budget = UNITS_PER_EXIT - done;
        uint32_t batch = units > budget ? budget : units;
        int32_t n = 0;

        if (opcode == OUTW) {
            n = sound_words(process, dst, src, batch);
        } else if (!backwards) {
            n = span(process, opcode, dst, src, batch);
        }

        if (n < 0) {
            return false;
        }
        if (n) {
            if (opcode != OUTW) {
                dst += width * n;
            }
            if (move || opcode == OUTW) {
                src += width * n;
            }
            done += n;
            units -= n;
            continue;
        }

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
