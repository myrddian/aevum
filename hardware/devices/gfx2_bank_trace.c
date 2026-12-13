/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_bank_trace.h"

#include "cons32_machine.h"
#include "gfx2_pp.h"

#include <string.h>

/* Host-only streams. Reserve whole records or invalidate the capture. */
static uint32_t *reserve_record(Gfx2BankTrace *trace, uint32_t count)
{
    if (trace->words == NULL) {
        return NULL;
    }
    uint32_t used = trace->words[1];
    if (used > trace->capacity || count > trace->capacity - used) {
        trace->words[1] = 0;
        trace->words = NULL;
        return NULL;
    }
    trace->words[1] += count;
    return trace->words + used;
}

static void gfx2_bank_attach(Gfx2BankTrace *trace, uint32_t *words, uint32_t capacity)
{
    trace->words = capacity >= 2 ? words : NULL;
    trace->capacity = capacity;
    trace->timing = false;
    if (trace->words != NULL) {
        words[0] = UINT32_C(0x424e4b01);
        words[1] = 2;
    }
}

void cons32_gfx_profile_banks(void *profile, uint32_t *words, uint32_t capacity)
{
    gfx2_bank_attach(gfx2_profile_bank_sink(profile), words, capacity);
}

void cons32_gfx_profile_refills(void *profile, uint32_t *words, uint32_t capacity)
{
    Gfx2BankTrace *trace = gfx2_profile_bank_sink(profile);
    gfx2_bank_attach(trace, words, capacity);
    if (trace->words != NULL) {
        trace->timing = true;
        words[0] = UINT32_C(0x52464c01);
    }
}

void gfx2_bank_frame(Gfx2BankTrace *trace, uint32_t frame)
{
    uint32_t *record = reserve_record(trace, 2);
    if (record != NULL) {
        record[0] = UINT32_MAX;
        record[1] = frame;
    }
}

/* Hints and ROWTAB are outside instruction issue. Demand fills are collected
 * per word because the functional model visits every word of one lane first. */
void gfx2_bank_fill(Gfx2BankTrace *trace, Gfx2Reads *reads, uint32_t block, bool map, bool setup)
{
    if (!trace->timing || trace->words == NULL) {
        return;
    }
    if (setup) {
        uint32_t *record = reserve_record(trace, 1);
        if (record != NULL) {
            *record = UINT32_C(0xf0000000) | (uint32_t)map << 21 | block;
        }
    } else if (reads->fills < 8) {
        /* Four lanes, up to two lines per unaligned map pair. */
        reads->line[reads->fills++] = block;
    }
}

void gfx2_bank_barrier(Gfx2BankTrace *trace)
{
    if (trace->timing) {
        uint32_t *record = reserve_record(trace, 1);
        if (record != NULL) {
            *record = UINT32_C(0xe0000000);
        }
    }
}

/* Historical control. Equal byte addresses have already been broadcast. */
uint32_t gfx2_bank_extra(const Gfx2Reads *read)
{
    uint32_t bank[4] = {0};
    uint32_t rounds = 1;
    for (uint32_t i = 0; i < read->count; i++) {
        uint32_t n = ++bank[read->address[i] % 4];
        if (rounds < n) {
            rounds = n;
        }
    }
    return rounds - 1;
}

void gfx2_bank_fetch(Gfx2BankTrace *trace, uint32_t fetch, const Gfx2Reads *input,
                     const Gfx2Reads *map)
{
    uint32_t op = GFX2_FETCH_FOP(fetch);
    if (!trace->timing && (op == GFX2_FOP_NOP || op == GFX2_FOP_DST)) {
        return;
    }
    uint32_t n = 1 + input->count + map->count;
    uint32_t *record = reserve_record(trace, n + input->fills + map->fills);
    if (record == NULL) {
        return;
    }
    record[0] = GFX2_FETCH_CM(fetch) << 20 | op << 16 | map->samples << 12 | input->samples << 8 |
                map->count << 4 | input->count;
    memcpy(record + 1, input->address, input->count * sizeof(uint32_t));
    memcpy(record + 1 + input->count, map->address, map->count * sizeof(uint32_t));
    if (trace->timing) {
        record[0] |= input->fills << 24 | map->fills << 28;
        memcpy(record + n, input->line, input->fills * sizeof(uint32_t));
        memcpy(record + n + input->fills, map->line, map->fills * sizeof(uint32_t));
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
