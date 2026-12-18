/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_profile.h"

#include "cons32_machine.h"
#include "gfx2_bank_trace.h"
#include "graphics_layout.h"
#include "video_internal.h"

#include <string.h>

/* A bounded ring of complete frames. Leave room for the longest legal frame before its
 * first command. The ring and byte tags belong to the caller, never to the device. */
#define FRAMES 512u
#define EVENTS 65536u
#define LINE_BYTES 64u

typedef struct {
    uint32_t index, opcode, band, edges, vram, lines64, first, end;
    uint32_t slot, groups, pixels, writes, issued, fetch, alu, cycles;
    uint32_t word_cycles, input, map, rowtab, dst, unique, input_extra, map_extra;
    uint32_t tex, tile, spr, affine, reg, bypass, load, store;
    uint32_t base, stride, width, rows;
} Record;

typedef struct {
    uint32_t first, frame, commit, blank, cost, unique, count, phase;
} Frame;

struct Gfx2Profile {
    Gfx2BankTrace banks;
    Gfx2PpStats stats;
    uint32_t fetch[GFX2_PROGRAM_WORDS_MAX];
    uint32_t *trace;
    uint32_t capacity;
    Frame frames[FRAMES];
    Record events[EVENTS];
    uint32_t total, kept, next, used, band, word, words;
    Gfx2Reads input[GFX2_PROGRAM_WORDS_MAX], map[GFX2_PROGRAM_WORDS_MAX];
    uint16_t seen[TRAM_INPUT_MAX + TRAM_MAP_MAX];
};

_Static_assert(GFX2_COMMAND_CAP <= UINT16_MAX, "one nonzero tag per command");
_Static_assert(sizeof(Record) == CONS32_GFX_PROFILE_WORDS * sizeof(uint32_t), "profile layout");

Gfx2PpStats *gfx2_profile_stats(Gfx2Profile *p)
{
    return &p->stats;
}

uint32_t cons32_gfx_profile_size(void)
{
    return (uint32_t)sizeof(Gfx2Profile);
}

Gfx2BankTrace *gfx2_profile_bank_sink(void *profile)
{
    return &((Gfx2Profile *)profile)->banks;
}

void gfx2_profile_refill(Gfx2Profile *p, uint32_t space, uint32_t block, bool setup)
{
    p->stats.refills++;
    p->stats.refill_bytes += GFX2_CACHE_LINE;
    bool map = space == GFX2_SPACE_MAP;
    Gfx2Reads *reads = map ? &p->map[p->word] : &p->input[p->word];
    gfx2_bank_fill(&p->banks, reads, block, map, setup);
}

uint32_t cons32_gfx_profile_read(const void *profile, uint32_t back, uint32_t *summary,
                                 uint32_t *words, uint32_t capacity)
{
    const Gfx2Profile *p = profile;
    if (p == NULL || back >= p->kept) {
        return 0;
    }
    const Frame *f = &p->frames[(p->total - 1 - back) % FRAMES];
    uint32_t header[CONS32_GFX_PROFILE_HEADER] = {
        p->total, p->kept, f->frame, f->commit, f->blank, f->cost, f->unique, f->count, f->phase};
    memcpy(summary, header, sizeof header);
    for (uint32_t i = 0; i < f->count && i < capacity; i++) {
        memcpy(words + i * CONS32_GFX_PROFILE_WORDS, &p->events[(f->first + i) % EVENTS],
               sizeof(Record));
    }
    return f->count;
}

/* Optional ordered trace for offline experiments. All record addresses fit in 28 bits.
 * A partial capture is unusable because earlier LOADs and writes determine later samples. */
enum trace_op {
    TRACE_INPUT,
    TRACE_MAP,
    TRACE_ROWTAB,
    TRACE_FRAME,
    TRACE_LOAD_INPUT,
    TRACE_LOAD_MAP,
    TRACE_WRITE,
    TRACE_UPLOAD,
    TRACE_SCRATCH,
    TRACE_MANAGED_INPUT,
    TRACE_MANAGED_MAP,
    TRACE_MANAGED_ROWTAB,
    TRACE_HINT_INPUT,
    TRACE_HINT_MAP
};

void cons32_gfx_profile_trace(void *profile, uint32_t *words, uint32_t capacity)
{
    Gfx2Profile *p = profile;
    p->trace = capacity >= 5 ? words : NULL;
    p->capacity = capacity;
    if (p->trace != NULL) {
        words[0] = UINT32_C(0x54524101);
        words[1] = 5;
        words[2] = words[3] = words[4] = 0;
    }
}

static void emit(Gfx2Profile *p, uint32_t word)
{
    if (p->trace == NULL) {
        return;
    }
    uint32_t used = p->trace[1];
    if (used == p->capacity) {
        p->trace[1] = 0;
        p->trace = NULL;
        return;
    }
    p->trace[used] = word;
    p->trace[1] = used + 1;
}

static void trace_write(Gfx2Profile *p, uint32_t base, uint32_t stride, uint32_t width,
                        uint32_t rows)
{
    emit(p, (uint32_t)TRACE_WRITE << 28 | base);
    emit(p, stride);
    emit(p, width);
    emit(p, rows);
}

void gfx2_profile_upload(Gfx2Profile *p, uint32_t address)
{
    emit(p, (uint32_t)TRACE_UPLOAD << 28 | address);
}

static Frame *current(Gfx2Profile *p)
{
    return &p->frames[(p->total - 1) % FRAMES];
}

void gfx2_profile_begin(const Gfx2Cp *cp, uint32_t cost)
{
    Gfx2Profile *p = cp->profile;
    while (p->kept == FRAMES || EVENTS - p->used < GFX2_COMMAND_CAP) {
        p->used -= p->frames[(p->total - p->kept) % FRAMES].count;
        p->kept--;
    }
    p->total++;
    p->kept++;
    p->band = 0;
    p->stats = (Gfx2PpStats){0};
    const uint8_t *s = cp->memory;
    *current(p) = (Frame){
        .first = p->next,
        .frame = gfx2_word(s, GFX2_FRAME_STARTED),
        .commit = gfx2_word(s, GFX2_FRAME_COMMIT),
        .blank = gfx2_word(s, GFX2_START_BLANK),
        .phase = gfx2_word(s, GFX2_START_PHASE),
        .cost = cost,
    };
    if (p->trace != NULL) {
        p->trace[2] = reg_read(s, TRAM_INPUT_BYTES);
        p->trace[3] = reg_read(s, TRAM_MAP_BYTES);
        p->trace[4] = reg_read(s, VRAM_BYTES);
        emit(p, (uint32_t)TRACE_FRAME << 28);
        emit(p, current(p)->frame);
    }
    gfx2_bank_frame(&p->banks, current(p)->frame);
    memset(p->seen, 0, sizeof p->seen);
}

void gfx2_profile_command(const Gfx2Cp *cp, uint32_t opcode)
{
    Gfx2Profile *p = cp->profile;
    if (opcode == GFX2_OP_BANDS) {
        p->band++;
    }
    uint32_t fills = gfx2_word(cp->memory, GFX2_CACHE_FILLS);
    p->events[p->next] = (Record){
        .index = cp->index,
        .opcode = opcode,
        .band = cp->band.open || opcode == GFX2_OP_BANDS ? p->band : 0,
        .edges = (uint32_t)cp->cost + fills * GFX2_CACHE_SETUP,
        .vram = (uint32_t)cp->bytes + fills * GFX2_CACHE_LINE,
    };
}

void gfx2_profile_finish(const Gfx2Cp *cp)
{
    Gfx2Profile *p = cp->profile;
    Record *r = &p->events[p->next];
    uint32_t fills = gfx2_word(cp->memory, GFX2_CACHE_FILLS);
    r->edges = (uint32_t)cp->cost + fills * GFX2_CACHE_SETUP - r->edges;
    if (cp->ended) {
        if (graphics_is_compact(cp->memory)) {
            current(p)->cost = gfx2_word(cp->memory, GFX2_FRAME_COST) + (uint32_t)cp->cost +
                               gfx2_word(cp->memory, GFX2_EXPORT_SERVICE);
        } else {
            current(p)->cost += fills * GFX2_CACHE_COST;
        }
    }
    r->vram = (uint32_t)cp->bytes + fills * GFX2_CACHE_LINE - r->vram;
    if (r->opcode == GFX2_OP_DRAW || r->opcode == GFX2_OP_DRAWD || r->opcode == GFX2_OP_LOAD) {
        gfx2_bank_barrier(&p->banks);
        r->lines64 += (r->vram - r->load) / LINE_BYTES;
    }
    if (r->opcode == GFX2_OP_ENDB || r->opcode == GFX2_OP_STORE) {
        r->store = r->vram;
    }
    if (r->opcode == GFX2_OP_ENDB && cp->band.open) {
        p->band++;
    }
    current(p)->count++;
    p->used++;
    p->next = (p->next + 1) % EVENTS;
}

/* Aligned 64-byte lines spanned per row, without merging adjacent rows. LOAD sources and
 * ENDB destinations only. A display page base is only word aligned, so include it. */
void gfx2_profile_rows(Gfx2Profile *p, uint32_t offset, uint32_t stride, uint32_t width,
                       uint32_t rows)
{
    if (width == 0) {
        return;
    }
    Record *r = &p->events[p->next];
    if (p->trace != NULL && r->opcode == GFX2_OP_ENDB) {
        trace_write(p, offset, stride, width, rows);
    }
    r->base = offset;
    r->stride = stride;
    r->width = width;
    r->rows = rows;
    for (uint32_t i = 0; i < rows; i++) {
        uint32_t start = (offset + i * stride) % LINE_BYTES;
        r->lines64 += (start + width + LINE_BYTES - 1) / LINE_BYTES;
    }
}

/* Record the actual clipped rectangles. For conditional writes and lines use the
 * whole destination box as a conservative invalidation. Scratch copies require a
 * different model from read-only demand caching. */
void gfx2_profile_transfer(const Gfx2Cp *cp, uint32_t opcode, const Gfx2Transfer *transfer)
{
    Gfx2Profile *p = cp->profile;
    const VideoBlit *b = &transfer->blit;
    if (b->width == 0 || b->height == 0) {
        return;
    }
    if (opcode == GFX2_OP_LOAD) {
        uint8_t *base = gfx2_surface_memory(cp, &transfer->source);
        uint32_t page = (uint32_t)(base - cp->memory) - gfx2_offset_vram(cp->memory);
        uint32_t src = page + b->source.offset;
        bool map = transfer->destination.space == GFX2_SPACE_MAP;
        uint32_t op = map ? TRACE_LOAD_MAP : TRACE_LOAD_INPUT;
        Record *r = &p->events[p->next];
        if (transfer->destination.managed) {
            op = map ? TRACE_HINT_MAP : TRACE_HINT_INPUT;
            r->base = src;
            r->stride = b->source.stride;
            r->width = b->width;
            r->rows = b->height;
        } else {
            gfx2_profile_rows(p, src, b->source.stride, b->width, b->height);
            r->load = b->width * b->height;
        }
        emit(p, op << 28 | src);
        emit(p, b->destination.offset);
        emit(p, b->source.stride);
        emit(p, b->destination.stride);
        emit(p, b->width);
        emit(p, b->height);
        emit(p, cp->band.open ? 1u : 0u);
    } else if (opcode == GFX2_OP_MOVE || opcode == GFX2_OP_STORE) {
        emit(p, (uint32_t)TRACE_SCRATCH << 28);
    } else if (p->trace != NULL) {
        uint8_t *base = gfx2_surface_memory(cp, &transfer->destination);
        uint32_t page = (uint32_t)(base - cp->memory) - gfx2_offset_vram(cp->memory);
        trace_write(p, page + b->destination.offset, b->destination.stride, b->width, b->height);
    }
}

/* Does a same-word ALU operand depend on FETCH forwarding? */
static bool bypass(uint32_t fetch, uint32_t alu)
{
    uint32_t op = GFX2_ALU_AOP(alu);
    if (op == GFX2_AOP_NOP || op == GFX2_AOP_LDX || op == GFX2_AOP_LDY) {
        return false;
    }
    uint32_t rd = GFX2_FETCH_RD(fetch);
    bool a = op != GFX2_AOP_LDI && op != GFX2_AOP_LDU && GFX2_ALU_RA(alu) == rd;
    bool b = op != GFX2_AOP_OUT && !GFX2_ALU_I(alu) && GFX2_ALU_RB(alu) == rd;
    return a || b;
}

void gfx2_profile_draw(const Gfx2Cp *cp, const Gfx2Rect *rect, const Gfx2PpWord *words)
{
    Gfx2Profile *p = cp->profile;
    Record *r = &p->events[p->next];
    uint32_t pitch = gfx2_band_pitch(cp);
    uint32_t top = gfx2_band_top(cp);
    uint32_t rows = (uint32_t)(rect->y1 - rect->y0);
    uint32_t g = (uint32_t)((rect->x1 - 1) / 4 - rect->x0 / 4 + 1) * rows;
    r->first = ((uint32_t)rect->y0 - top) * pitch + (uint32_t)rect->x0;
    r->end = ((uint32_t)rect->y1 - top - 1) * pitch + (uint32_t)rect->x1;
    r->slot = cp->program.first;
    r->groups = g;
    r->pixels = rows * (uint32_t)(rect->x1 - rect->x0);
    r->issued = g * (cp->expanded ? cp->expanded : cp->program.count);
    p->stats.pairs += r->issued;
    p->stats.lanes += (uint64_t)r->pixels * (cp->expanded ? cp->expanded : cp->program.count);
    r->cycles = r->issued * cp->program.charge;
    p->words = cp->program.count;
    uint32_t repeat[2], depth = 0;
    uint64_t instances = g;
    for (uint32_t j = 0; j < p->words; j++) {
        uint32_t f = words[j].fetch;
        uint32_t alu = GFX2_ALU_AOP(words[j].alu);
        if (alu == GFX2_REPEAT) {
            repeat[depth] = 1 + (words[j].alu & 255u);
            instances *= repeat[depth++];
        } else if (alu == GFX2_ENDREP) {
            instances /= repeat[--depth];
        } else {
            p->stats.remaps += alu == GFX2_AOP_REMAP ? instances : 0;
            p->stats.fetches += GFX2_FETCH_FOP(f) != GFX2_FOP_NOP ? instances : 0;
        }
        p->fetch[j] = f;
        uint32_t op = GFX2_FETCH_FOP(f);
        r->alu += GFX2_ALU_AOP(words[j].alu) != GFX2_AOP_NOP ? g : 0;
        r->word_cycles += g * gfx2_fetch_charge(f);
        if (op == GFX2_FOP_NOP) {
            continue;
        }
        r->fetch += g;
        r->bypass += bypass(f, words[j].alu) ? g : 0;
        r->tex += op == GFX2_FOP_TEX ? g : 0;
        r->tile += op == GFX2_FOP_TILE ? g : 0;
        r->spr += op == GFX2_FOP_SPR ? g : 0;
        r->dst += op == GFX2_FOP_DST ? r->pixels : 0;
        r->affine += GFX2_FETCH_CM(f) == GFX2_CM_AFF ? g : 0;
        r->reg += GFX2_FETCH_CM(f) == GFX2_CM_REG ? g : 0;
    }
}

void gfx2_profile_word(Gfx2Profile *p, uint32_t j)
{
    p->word = j;
}

void gfx2_profile_read(Gfx2Profile *p, uint32_t space, uint32_t offset, uint32_t bytes,
                       uint32_t capacity)
{
    Record *r = &p->events[p->next];
    Frame *f = current(p);
    bool map = space == GFX2_SPACE_MAP;
    uint32_t op = map ? TRACE_MAP : bytes == 4 ? TRACE_ROWTAB : TRACE_INPUT;
    emit(p, (op + (capacity ? TRACE_MANAGED_INPUT : 0u)) << 28 | offset);
    uint16_t tag = (uint16_t)(f->count + 1);
    for (uint32_t j = 0; j < bytes; j++) {
        uint32_t pos = capacity ? (offset + j) & (capacity - 1) : offset + j;
        uint32_t i = pos + (map ? TRAM_INPUT_MAX : 0);
        f->unique += p->seen[i] == 0;
        r->unique += p->seen[i] != tag;
        p->seen[i] = tag;
    }
    if (bytes == 4) {
        r->rowtab += bytes;
        return;
    }
    r->map += map ? bytes : 0;
    r->input += map ? 0 : bytes;
    Gfx2Reads *reads = map ? &p->map[p->word] : &p->input[p->word];
    reads->samples++;
    for (uint32_t i = 0; i < reads->count; i++) {
        if (reads->address[i] == offset) {
            return;
        }
    }
    /* A FETCH reads at most one address in this space per lane. */
    if (reads->count < 4) {
        reads->address[reads->count++] = offset;
    }
}

/* A group takes at least as many service rounds as its busiest bank. Count rounds above
 * one for each fetch slot. A separate map port serves one distinct entry per round. */
void gfx2_profile_pixel(Gfx2Profile *p, bool wrote, bool end_group)
{
    Record *r = &p->events[p->next];
    r->writes += wrote;
    if (!end_group) {
        return;
    }
    for (uint32_t j = 0; j < p->words; j++) {
        Gfx2Reads *read = &p->input[j];
        if (p->banks.words != NULL) {
            gfx2_bank_fetch(&p->banks, p->fetch[j], read, &p->map[j]);
        }
        r->input_extra += gfx2_bank_extra(read);
        if (p->map[j].count > 0) {
            r->map_extra += p->map[j].count - 1;
        }
        read->count = read->samples = read->fills = 0;
        p->map[j].count = p->map[j].samples = p->map[j].fills = 0;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
