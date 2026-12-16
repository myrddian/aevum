/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_profile.h"

#include <stddef.h>
#include <string.h>

/* The rectangle runner (pixel-processor ISA v1, §Lanes and groups, §Lane state; rulings D8 and
 * D11). The model runs the program once per active pixel, which lane independence makes equal
 * to a run per group. A run reads the band's output buffer and the row table through raw V2
 * pointers, each formed only after its offset is checked in 64 bits, and writes only the band's
 * buffer; ENDB stores it. */

#define ROWTAB_WORD_BYTES 4

/* Row y of the table holds k words at BASE + y x STRIDE. ROWTAB kept 4 x k within the row's
 * bytes, and the surface check kept the extent inside its backing space; a word that failed either
 * guard would leave its uniform alone. A word may sit at any byte address (ruling D11). */
static void row_override(const Gfx2Cp *cp, uint32_t y, uint32_t *uniform)
{
    Gfx2Surface table;
    if (!gfx2_surface_read(cp->set, cp->rowtab.slot, &table) || y >= table.height ||
        table.space != GFX2_SPACE_INPUT) {
        return;
    }
    uint64_t row = (uint64_t)table.base + (uint64_t)y * table.stride;
    uint64_t extent = (uint64_t)table.base + (uint64_t)(table.height - 1) * table.stride +
                      table.row_bytes;
    uint64_t space = reg_read(cp->memory, TRAM_INPUT_BYTES);
    const uint8_t *input = cp->memory + gfx2_offset_tram_input(cp->memory);
    for (uint32_t j = 0; j < cp->rowtab.count; j++) {
        uint64_t end = row + ROWTAB_WORD_BYTES * (uint64_t)(j + 1);
        uint32_t target = cp->rowtab.first + j;
        if (end > extent || target >= GFX2_UNIFORMS) {
            continue;
        }
        if (table.managed) {
            uniform[target] = le_read(gfx2_cache_read(cp, table.space, (uint32_t)end - 4, 4));
        } else if (end <= space) {
            if (cp->profile != NULL) {
                gfx2_profile_read(cp->profile, GFX2_SPACE_INPUT, (uint32_t)end - ROWTAB_WORD_BYTES,
                                  ROWTAB_WORD_BYTES, 0);
            }
            uniform[target] = le_read(input + end - ROWTAB_WORD_BYTES);
        }
    }
}

void gfx2_pp_row_uniforms(const Gfx2Cp *cp, uint32_t y, Gfx2PpRow *row)
{
    row->cp = cp;
    for (uint32_t i = 0; i < GFX2_UNIFORMS; i++) {
        row->uniform[i] = cp->uniform[i];
    }
    if (cp->rowtab.enabled && cp->memory != NULL) {
        row_override(cp, y, row->uniform);
    }
}

/* One run: registers zero and P set, then each word's FETCH and its ALU. */
static void lane_run(const Gfx2PpRow *row, const Gfx2PpWord *words, uint32_t count,
                     Gfx2Lane *lane)
{
    uint32_t depth = 0, start[2], remaining[2];
    for (uint32_t j = 0; j < count; j++) {
        uint32_t fetch = words[j].fetch;
        uint32_t op = GFX2_ALU_AOP(words[j].alu);
        if (op == GFX2_REPEAT) {
            start[depth] = j;
            remaining[depth++] = 1 + (words[j].alu & 255u);
            continue;
        }
        if (op == GFX2_ENDREP) {
            if (--remaining[depth - 1]) {
                j = start[depth - 1];
            } else {
                depth--;
            }
            continue;
        }
        if (GFX2_FETCH_FOP(fetch) != GFX2_FOP_NOP) {
            if (row->cp->profile != NULL) {
                gfx2_profile_word(row->cp->profile, j);
            }
            lane->r[GFX2_FETCH_RD(fetch)] = gfx2_pp_fetch(row, fetch, lane);
        }
        gfx2_pp_pair_alu(row, fetch, words[j].alu, lane);
    }
}

/* The pixels [x0, x1) of target row y, whose bytes start at line. */
static void row_run(const Gfx2PpRow *row, const Gfx2PpWord *words, const Gfx2Rect *rect,
                    int32_t y, uint8_t *line, bool read_dst)
{
    uint32_t count = row->cp->program.count;
    for (int32_t x = rect->x0; x < rect->x1; x++) {
        Gfx2Lane lane = {.p = true, .x = x, .y = y, .before = read_dst ? line[x] : 0};
        lane_run(row, words, count, &lane);
        if (row->cp->profile != NULL) {
            gfx2_profile_pixel(row->cp->profile, lane.wrote, (x & 3) == 3 || x + 1 == rect->x1);
        }
        if (lane.wrote) {
            uint32_t format = row->cp->band.format;
            uint32_t bytes = format ? 1u << (format - 1) : 1;
            for (uint32_t i = 0; i < bytes; i++) {
                line[(uint32_t)x * bytes + i] = (uint8_t)(lane.out >> (8 * i));
            }
        }
    }
}

/* The rectangle is clipped to the target and the band, so a pixel is at buffer byte
 * (y - top) x Wp + x, and BANDS kept rows x Wp inside the buffer. The guards restate that in 64
 * bits before a pointer is formed: a row that failed one would draw nothing. */
void gfx2_pp_draw(const Gfx2Cp *cp, const Gfx2Rect *rect)
{
    uint32_t count = cp->program.count;
    if (cp->memory == NULL || !cp->band.open || count < 1 || count > GFX2_PROGRAM_WORDS_MAX) {
        return;
    }
    int64_t top = gfx2_band_top(cp);
    uint64_t pitch = gfx2_band_pitch(cp);
    uint64_t space = reg_read(cp->memory, TRAM_OUTPUT_BYTES);
    uint32_t bytes = cp->band.format ? 1u << (cp->band.format - 1) : 1;
    if (rect->x0 < 0 || rect->x0 >= rect->x1 || (uint64_t)rect->x1 * bytes > pitch || rect->y0 < top) {
        return;
    }
    bool read_dst = false;
    Gfx2PpWord words[GFX2_PROGRAM_WORDS_MAX];
    for (uint32_t j = 0; j < count; j++) {
        words[j] = gfx2_program_word(cp->set, cp->program.first, j);
        if (GFX2_FETCH_FOP(words[j].fetch) == GFX2_FOP_DST) {
            read_dst = true;
        }
    }
    if (cp->profile != NULL) {
        gfx2_profile_draw(cp, rect, words);
    }
    /* Exact CP clear pattern, NOP/LDI Rx,imm followed by NOP/OUT Rx.
     * Keep the instrumented path lane-by-lane for host profiling. */
    bool clear = graphics_is_compact(cp->memory) && cp->profile == NULL && count == 2 &&
                 !words[0].fetch && !words[1].fetch &&
                 (words[0].alu & UINT32_C(0xfc7f0000)) == GFX2_ALUI(GFX2_AOP_LDI, 0, 0, 0) &&
                 words[1].alu == GFX2_ALU(GFX2_AOP_OUT, 0, GFX2_ALU_RD(words[0].alu), 0);
    uint8_t *buffer = gfx2_band_buffer(cp);
    for (int32_t y = rect->y0; y < rect->y1; y++) {
        uint64_t line = (uint64_t)(y - top) * pitch;
        if (line + (uint64_t)rect->x1 * bytes > space) {
            return;
        }
        Gfx2PpRow row;
        gfx2_pp_row_uniforms(cp, (uint32_t)y, &row);
        if (clear) {
            memset(buffer + line + rect->x0, (uint8_t)words[0].alu, (size_t)(rect->x1 - rect->x0));
            continue;
        }
        row_run(&row, words, rect, y, buffer + line, read_dst);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
