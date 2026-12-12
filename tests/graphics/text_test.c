/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32_text.h>
#include <cons32_draw.h>
#include <stddef.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)
#define OK(call) CHECK((call) == CONS32_DEVICE_OK)
#define INVALID(call) CHECK((call) == CONS32_DEVICE_INVALID)
#define BUSY(call) CHECK((call) == CONS32_DEVICE_BUSY)

static uint8_t rows[4096];
static const uint8_t glyphs[] = {0, 10, 255, 10, 0};

typedef struct {
    CoreContext ctx;
    TextFont font;
    TextRun a, b;
    CoreView dst;
} Fixture;

/* Leave room for only the first atlas view. After the second fails, freeing
 * one more slot must suffice for a complete retry. */
static int rollback(CoreContext ctx)
{
    CoreView views[128];
    uint32_t used = 0;
    TextFont font = 123;
    while (used < 128 && core_backbuffer(ctx, CORE_RASTER_BACK, &views[used]) == CONS32_DEVICE_OK) {
        used++;
    }
    CHECK(used >= 2);
    OK(core_drop_view(ctx, views[--used]));
    CHECK(text_open(ctx, rows, 1, &font) == CONS32_DEVICE_NO_SPACE);
    CHECK(font == 123);
    OK(core_drop_view(ctx, views[--used]));
    OK(text_open(ctx, rows, 1, &font));
    OK(text_close(font));
    while (used) {
        OK(core_drop_view(ctx, views[--used]));
    }
    return 0;
}

static int places(Fixture *f)
{
    uint8_t long_run[128];
    TextRun run;
    CoreRect bounds;
    uint32_t revision;
    memset(long_run, 255, sizeof(long_run));
    INVALID(text_open(f->ctx, rows, 0, &f->font));
    INVALID(text_open(f->ctx, rows, 257, &f->font));
    OK(text_open(f->ctx, rows, 1, &f->font));
    INVALID(text_reserve(f->font, 129, &run));
    OK(text_reserve(f->font, 128, &run));
    CHECK(text_reserve(f->font, 1, &f->a) == CONS32_DEVICE_NO_SPACE);
    OK(text_set(run, long_run, 127));
    OK(text_measure(run, &bounds));
    CHECK(bounds.w == 1016 && bounds.h == 16);
    OK(text_set(run, long_run, 128));
    OK(text_measure(run, &bounds));
    CHECK(bounds.w == 1024);
    OK(text_release(run));
    INVALID(text_release(run));
    OK(text_reserve(f->font, 5, &f->a));
    OK(text_reserve(f->font, 120, &f->b));
    BUSY(text_close(f->font));
    OK(text_revision(f->a, &revision));
    CHECK(revision == 1);
    OK(text_set(f->a, NULL, 0));
    OK(text_set(f->b, glyphs, 1));
    INVALID(text_set(f->a, NULL, 1));
    INVALID(text_set(f->a, glyphs, 6));
    OK(text_revision(f->a, &revision));
    CHECK(revision == 1);
    return 0;
}

static int masks(Fixture *f)
{
    TextMask a, b;
    CoreFrame frame, bad = {0};
    CoreSurface s;
    CoreView view;
    CoreInk ink = {3, 1, 1, 0};
    OK(core_begin(f->ctx, &frame));
    INVALID(text_mask(&bad, f->a, &a));
    OK(text_mask(&frame, f->a, &a));
    CHECK(!a.view && !a.area.w && a.area.h == 16 && a.revision == 1);
    OK(text_set(f->a, glyphs, 5));
    OK(text_draw(&frame, f->dst, f->a, -40, 0, ink));
    OK(text_set(f->a, glyphs, 5));
    INVALID(text_draw(&frame, f->dst, f->a, -32769, 0, ink));
    ink.logic = 4;
    INVALID(text_draw(&frame, f->dst, f->a, -40, 0, ink));
    OK(text_mask(&frame, f->a, &a));
    OK(text_mask(&frame, f->a, &b));
    CoreList list;
    INVALID(core_compile(&frame, &list));
    CHECK(a.view == b.view && a.area.w == 40 && a.revision == 2);
    OK(core_view_info(f->ctx, a.view, &s));
    CHECK(s.width == 40 && s.stride == 128 && s.bpp == 1 && (s.flags & CORE_READ_ONLY));
    INVALID(core_drop_view(f->ctx, a.view));
    INVALID(core_subview(f->ctx, a.view, a.area, &view));
    BUSY(text_release(f->a));
    BUSY(text_set(f->a, glyphs, 3));
    BUSY(text_reload(f->font, rows));
    OK(text_mask(&frame, f->b, &b));
    OK(core_view_info(f->ctx, b.view, &s));
    CHECK(s.offset == 8 && s.width == 8);
    OK(core_discard(&frame));
    INVALID(core_view_info(f->ctx, a.view, &s));
    return 0;
}

static int submit(Fixture *f, CoreList list, uint32_t bytes)
{
    CoreFrame frame;
    CoreFence fence;
    CoreSurface s;
    CoreStatus status;
    TextMask mask;
    CoreInk ink = {3, 1, 1, 0};
    OK(core_begin_list(f->ctx, list, &frame));
    OK(text_draw(&frame, f->dst, f->a, -3, 0, ink));
    ink.opaque = 0;
    OK(text_draw(&frame, f->dst, f->b, 0, 0, ink));
    OK(text_mask(&frame, f->a, &mask));
    OK(core_submit(&frame, &fence));
    INVALID(core_view_info(f->ctx, mask.view, &s));
    OK(text_set(f->a, glyphs, mask.area.w / 8));
    OK(core_wait(f->ctx, fence, CORE_PUBLISHED, 1000));
    OK(core_status(f->ctx, &status));
    CHECK(status.uploaded_bytes == bytes);
    return 0;
}

static int uploads(Fixture *f)
{
    /* Places have reserved widths 8 and 120. Repeated use of a run through
     * both draw and mask needs only one upload to the selected copy. */
    CoreList list;
    CoreFrame frame;
    CoreRect panel = {0, 0, 32, 16};
    OK(core_begin(f->ctx, &frame));
    OK(draw_fill(&frame, f->dst, panel, 2, 0));
    OK(core_compile(&frame, &list));
    OK(core_discard(&frame));
    const uint32_t bytes[] = {2048, 2048, 0, 128, 128, 0, 2048};
    for (uint32_t i = 0; i < 7; i++) {
        if (i == 3) {
            OK(text_set(f->a, glyphs, 3));
        }
        if (i == 6) {
            OK(text_reload(f->font, rows));
        }
        int failed = submit(f, list, bytes[i]);
        if (failed) {
            return failed;
        }
    }
    OK(core_drop_list(f->ctx, list));
    uint32_t revision;
    OK(text_revision(f->a, &revision));
    CHECK(revision == 4);
    OK(text_release(f->a));
    OK(text_release(f->b));
    OK(text_close(f->font));
    INVALID(text_close(f->font));
    OK(text_open(f->ctx, NULL, 1, &f->font));
    OK(text_reload(f->font, NULL));
    OK(text_close(f->font));
    return 0;
}

int test_text(CoreContext ctx)
{
    Fixture f;
    CoreResource res;
    CoreSurface target = {0, 32, 16, 32, 8, CORE_VRAM, 0, 0};
    f.ctx = ctx;
    rows[0] = 0x81;
    rows[10 * 16 + 1] = 0xff;
    rows[255 * 16 + 2] = 0x7e;
    OK(core_alloc(ctx, CORE_VRAM, 512, 0, &res));
    OK(core_view(ctx, res, &target, &f.dst));
    int failed = rollback(ctx);
    if (!failed) {
        failed = places(&f);
    }
    if (!failed) {
        failed = masks(&f);
    }
    if (!failed) {
        failed = uploads(&f);
    }
    OK(core_release(ctx, res));
    return failed;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
