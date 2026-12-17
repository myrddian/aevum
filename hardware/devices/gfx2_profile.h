/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_GFX2_PROFILE_H
#define CONS32_GFX2_PROFILE_H

#include "gfx2_pp.h"
#include "gfx2_transfer.h"

/* Private live observation. Only the effect walk has a non-null profile. */
typedef struct Gfx2Profile Gfx2Profile;
/* Logical SIMD work and per-byte model probes in the current effect walk.
 * Host-only storage. Physical issue, merged sectors and waits belong to RTL. */
typedef struct {
    uint64_t pairs, lanes, fetches, remaps, hits, misses, refills, refill_bytes;
} Gfx2PpStats;
Gfx2PpStats *gfx2_profile_stats(Gfx2Profile *p);
void gfx2_profile_upload(Gfx2Profile *p, uint32_t address);
void gfx2_profile_transfer(const Gfx2Cp *cp, uint32_t opcode, const Gfx2Transfer *transfer);
void gfx2_profile_begin(const Gfx2Cp *cp, uint32_t cost);
void gfx2_profile_command(const Gfx2Cp *cp, uint32_t opcode);
void gfx2_profile_finish(const Gfx2Cp *cp);
void gfx2_profile_draw(const Gfx2Cp *cp, const Gfx2Rect *rect, const Gfx2PpWord *words);
void gfx2_profile_word(Gfx2Profile *p, uint32_t j);
void gfx2_profile_refill(Gfx2Profile *p, uint32_t space, uint32_t block, bool setup);
void gfx2_profile_read(Gfx2Profile *p, uint32_t space, uint32_t offset, uint32_t bytes,
                       uint32_t capacity);
void gfx2_profile_pixel(Gfx2Profile *p, bool wrote, bool end_group);
void gfx2_profile_rows(Gfx2Profile *p, uint32_t offset, uint32_t stride, uint32_t width,
                       uint32_t rows);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
