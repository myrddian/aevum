/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_GFX2_BANK_TRACE_H
#define CONS32_GFX2_BANK_TRACE_H

#include <stdbool.h>
#include <stdint.h>

/* Distinct byte addresses in one space for a single group and instruction. */
typedef struct {
    uint32_t address[4], count, samples;
    uint32_t line[8], fills;
} Gfx2Reads;

typedef struct {
    uint32_t *words;
    uint32_t capacity;
    bool timing;
} Gfx2BankTrace;

Gfx2BankTrace *gfx2_profile_bank_sink(void *profile);
void gfx2_bank_frame(Gfx2BankTrace *trace, uint32_t frame);
void gfx2_bank_barrier(Gfx2BankTrace *trace);
void gfx2_bank_fill(Gfx2BankTrace *trace, Gfx2Reads *reads, uint32_t block, bool map, bool setup);
uint32_t gfx2_bank_extra(const Gfx2Reads *read);
void gfx2_bank_fetch(Gfx2BankTrace *trace, uint32_t fetch, const Gfx2Reads *input,
                     const Gfx2Reads *map);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
