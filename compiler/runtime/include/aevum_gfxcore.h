/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_GFXCORE_H
#define AEVUM_GFXCORE_H

#include <aevum_device.h>
#include <aevum_gfx_values.h>

#define CORE_VERSION 1u
#define CORE_1024 0u
#define CORE_640 1u
#define CORE_TEXT_OVERLAY 1u
#define CORE_HIDDEN 2u
#define CORE_VRAM 0u
#define CORE_INPUT 1u
#define CORE_MAP 2u
#define CORE_WRAP 1u
#define CORE_READ_ONLY 2u
#define CORE_MANAGED 4u /* input or map view of a VRAM allocation */
#define CORE_PAGE 4u
#define CORE_RASTER_BACK 1u
#define CORE_SCENE_BACK 2u
#define CORE_RASTER_FRONT 3u
#define CORE_SCENE_FRONT 4u
#define CORE_LIST 1u
#define CORE_DESCRIPTOR 2u
#define CORE_SURFACE 3u
#define CORE_COMMAND 4u
#define CORE_COST 5u
#define CORE_POOL 6u

typedef uint32_t CoreResource;
typedef struct {
    uint32_t offset, width, height, stride, bpp, space, flags, role;
} CoreSurface;

typedef struct {
    uint32_t tram_input, tram_map, tram_output, vram, epoch, width, height;
} CoreCaps;

typedef struct {
    uint32_t list_words, descriptor_words, uploaded_bytes, cost, refusal, index;
    uint32_t budget, required, available;
} CoreStatus;

/* Logical requirements of a complete draft, before changed-word elision. */
typedef struct {
    uint32_t list_words, surface_slots, data_slots, commands, vram_bytes, upload_bytes, cost;
} CoreMeasure;

typedef uint32_t CoreContext;
typedef uint32_t CoreView;
typedef uint32_t CoreFence;
typedef uint32_t CoreList;
typedef struct {
    uint32_t token;
} CoreFrame;
typedef struct {
    int32_t x, y, w, h;
} CoreRect;
typedef struct {
    uint32_t fg, bg, opaque, logic;
} CoreInk;

#define CORE_STARTED 1u
#define CORE_PUBLISHED 2u

AevumDeviceStatus core_subview(CoreContext ctx, CoreView parent, CoreRect bounds, CoreView *out);
AevumDeviceStatus core_drop_view(CoreContext ctx, CoreView view);
AevumDeviceStatus core_begin(CoreContext ctx, CoreFrame *frame);
/* Compile a closed draft prefix. Zero starts an ordinary, empty frame. */
AevumDeviceStatus core_compile(CoreFrame *frame, CoreList *out);
AevumDeviceStatus core_begin_list(CoreContext ctx, CoreList list, CoreFrame *frame);
AevumDeviceStatus core_submit_list(CoreContext ctx, CoreList list, CoreFence *fence);
AevumDeviceStatus core_drop_list(CoreContext ctx, CoreList list);
AevumDeviceStatus core_measure(CoreFrame *frame, CoreMeasure *out);
AevumDeviceStatus core_discard(CoreFrame *frame);
AevumDeviceStatus core_submit(CoreFrame *frame, CoreFence *fence);
AevumDeviceStatus core_wait(CoreContext ctx, CoreFence fence, uint32_t event, uint32_t timeout_ms);
AevumDeviceStatus core_load(CoreFrame *frame, CoreView dst, CoreView src);
/* Explicit scratch readback is unavailable on V2. ENDB still stores bands. */
AevumDeviceStatus core_store(CoreFrame *frame, CoreView dst, CoreView src);

AevumDeviceStatus core_open(uint32_t mode, uint32_t flags, CoreContext *out);
AevumDeviceStatus core_close(CoreContext ctx);
AevumDeviceStatus core_restore(CoreContext ctx);
AevumDeviceStatus core_caps(CoreContext ctx, CoreCaps *out);
AevumDeviceStatus core_status(CoreContext ctx, CoreStatus *out);
/* Synchronous Display Copper selection, independent of any frame draft. */
AevumDeviceStatus core_copper_commit(CoreContext ctx, const uint32_t *moves, uint32_t count);
AevumDeviceStatus core_copper_disable(CoreContext ctx);
AevumDeviceStatus core_palette(CoreContext ctx, uint32_t which, uint32_t first,
                                const uint32_t *rgb, uint32_t count);
/* Immediate display plane operations in CORE_1024. Row strides count cells. */
#define CORE_GLYPH_8X16 0u
#define CORE_GLYPH_8X8 1u
#define CORE_GLYPH_16X16 2u
typedef struct {
    uint32_t enabled, cell, font;
    int32_t origin_x, origin_y;
} CoreGlyphs;

AevumDeviceStatus core_glyphs(CoreContext ctx, const CoreGlyphs *config);
AevumDeviceStatus core_glyph_rows(CoreContext ctx, uint32_t x, uint32_t y, const uint32_t *cells,
                                   uint32_t stride, uint32_t count, uint32_t rows);
/* Repeat a packed glyph, using edge at the first and last columns of every row. */
AevumDeviceStatus core_glyph_fill(CoreContext ctx, CoreRect bounds, uint32_t cell, uint32_t edge);
AevumDeviceStatus core_glyph_move(CoreContext ctx, uint32_t dx, uint32_t dy, uint32_t sx,
                                   uint32_t sy, uint32_t w, uint32_t h);
AevumDeviceStatus core_glyph_load(CoreContext ctx, uint32_t first, const uint8_t *bits,
                                   uint32_t bytes);

AevumDeviceStatus core_alloc(CoreContext ctx, uint32_t space, uint32_t bytes, uint32_t flags,
                              CoreResource *out);
AevumDeviceStatus core_fits(CoreContext ctx, uint32_t bytes, const CoreResource *freed, uint32_t count);
AevumDeviceStatus core_release(CoreContext ctx, CoreResource res);
AevumDeviceStatus core_view(CoreContext ctx, CoreResource res, const CoreSurface *surface,
                             CoreView *out);
AevumDeviceStatus core_view_info(CoreContext ctx, CoreView view, CoreSurface *out);
AevumDeviceStatus core_backbuffer(CoreContext ctx, uint32_t role, CoreView *out);
AevumDeviceStatus core_upload(CoreContext ctx, CoreResource res, uint32_t offset,
                               const uint8_t *bytes, uint32_t count, uint32_t *done);

typedef uint32_t CoreProgram;
typedef uint32_t CoreBinding;

#define CORE_PP_V1 1u

AevumDeviceStatus core_program(CoreContext ctx, uint32_t isa, const uint32_t *words,
                                uint32_t pairs, CoreProgram *out);
AevumDeviceStatus core_drop_program(CoreContext ctx, CoreProgram program);
AevumDeviceStatus core_bind(CoreContext ctx, CoreProgram program, CoreBinding *out);
AevumDeviceStatus core_drop_binding(CoreContext ctx, CoreBinding binding);
AevumDeviceStatus core_bind_surface(CoreContext ctx, CoreBinding binding, uint32_t s,
                                     CoreView view);
AevumDeviceStatus core_bind_uniform(CoreContext ctx, CoreBinding binding, uint32_t u,
                                     uint32_t value);
#define CORE_PALETTE_ALL 16u
AevumDeviceStatus core_palette_load(CoreFrame *frame, CoreView source, uint32_t bank);
AevumDeviceStatus core_bind_table(CoreContext ctx, CoreBinding binding, uint32_t t, CoreView source);
AevumDeviceStatus core_bind_remap(CoreContext ctx, CoreBinding binding, uint32_t t,
                                   const uint8_t *indices);
AevumDeviceStatus core_bind_rows(CoreContext ctx, CoreBinding binding, CoreView rows,
                                  uint32_t first, uint32_t count);
/* A submitted job holds the draft resources until finish. Only one job
 * can be outstanding. Poll never blocks. Finish waits and consumes the job. */
typedef uint32_t CoreJob;
AevumDeviceStatus core_job_start(CoreFrame *frame, CoreJob *job);
AevumDeviceStatus core_job_poll(CoreContext ctx, CoreJob job);
AevumDeviceStatus core_job_finish(CoreContext ctx, CoreJob job, uint32_t first,
                                   uint32_t bytes, void *out);
/* Compact only. Reserve list bank 0 or 1 exclusively for the duration of this call. */
AevumDeviceStatus core_job_dma(CoreContext ctx, CoreJob job, uint32_t first,
                                uint32_t bytes, void *out, uint32_t bank);
/* Submit a numerical draft once and copy visible bytes of its last result. */
AevumDeviceStatus core_readback(CoreFrame *frame, uint32_t first, uint32_t bytes, void *out);
AevumDeviceStatus core_compute(CoreFrame *frame, CoreView target, CoreBinding id, uint32_t bits);
AevumDeviceStatus core_begin_bands(CoreFrame *frame, CoreView target, uint32_t backdrop);
AevumDeviceStatus core_draw(CoreFrame *frame, CoreBinding binding, CoreRect area);
AevumDeviceStatus core_end_bands(CoreFrame *frame);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
