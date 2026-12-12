/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libgfx/probe.h"

#include <string.h>

/* One binary for both machines. A warm buffered frame, with the queue appended at vblank.
 * Capture BLIT_EDGES after each synchronous V1 command. These dimensions fit one band,
 * and all glyphs and all queue entries have identical geometry and alignment. */
#define ICONS 8u
#define GLYPHS 40u
#define SAMPLES 5u

static const uint8_t line[] = "The quick brown fox jumps over the lazy ";
static uint32_t source[1024];
static Cons32GfxBlit copy;
static Cons32GfxBlit icons[ICONS];
static uint32_t bits;
static bool v1;

typedef struct {
    uint32_t fill, copy, expand, line, text, begin, add, submit, present;
    uint32_t work, total, blanks, device;
} Sample;

static int32_t prepare(void)
{
    Cons32GfxCaps caps;
    OK(gfx_open(CONS32_GFX_BUFFERED_1024, 0));
    OK(gfx_caps(&caps));
    v1 = caps.driver == CONS32_GFX_DRIVER_V1;
    memset(source, 0x5a, sizeof(source));
    OK(gfx_bitmap_alloc(64, 64, &copy.source));
    OK(gfx_bitmap_upload(copy.source, (uint8_t *)source, sizeof(source), 64));
    OK(gfx_bitmap_alloc(8, 64, &bits));
    OK(gfx_bitmap_upload(bits, (uint8_t *)source, 512, 8));
    copy.width = 64;
    copy.height = 64;
    copy.destination_x = 64;
    for (uint32_t i = 0; i < ICONS; i++) {
        icons[i] = copy;
        icons[i].width = 16;
        icons[i].height = 16;
        icons[i].destination_x = i * 16;
        icons[i].destination_y = 128;
    }
    return 0;
}

static uint32_t blit(void)
{
    return v1 ? *CONS32_BLIT_EDGES : 0;
}

static int32_t draw(Sample *s)
{
    uint32_t t = TimeEdges();
    OK(gfx_fill(0, 0, 64, 64, 3));
    s->fill = TimeEdges() - t;
    s->device = blit();

    t = TimeEdges();
    OK(gfx_blit(&copy));
    s->copy = TimeEdges() - t;
    s->device += blit();

    t = TimeEdges();
    OK(gfx_expand(128, 0, bits, 64, 64, 15, 1));
    s->expand = TimeEdges() - t;
    s->device += blit();

    t = TimeEdges();
    OK(gfx_line(192, 0, 255, 63, 7));
    s->line = TimeEdges() - t;
    s->device += blit();

    t = TimeEdges();
    OK(gfx_text(0, 80, line, GLYPHS, 15, CONS32_GFX_TRANSPARENT));
    s->text = TimeEdges() - t;
    s->device += GLYPHS * blit();
    return 0;
}

static int32_t frame(Sample *s)
{
    Cons32GfxFrame status;
    uint32_t blank = *CONS32_VIDEO_FRAME;
    uint32_t start = TimeEdges();
    int32_t error = draw(s);
    if (error) {
        return error;
    }
    uint32_t t = TimeEdges();
    OK(gfx_queue_begin());
    s->begin = TimeEdges() - t;
    t = TimeEdges();
    for (uint32_t i = 0; i < ICONS; i++) {
        OK(gfx_queue_add(&icons[i], CONS32_GFX_QUEUE_COPY));
    }
    s->add = TimeEdges() - t;
    t = TimeEdges();
    OK(gfx_queue_submit(CONS32_GFX_AT_VBLANK));
    s->submit = TimeEdges() - t;
    t = TimeEdges();
    OK(gfx_present(NULL));
    uint32_t end = TimeEdges();
    s->work = t - start;
    s->present = end - t;
    s->total = end - start;
    s->blanks = *CONS32_VIDEO_FRAME - blank;
    OK(gfx_frame_status(&status));
    if (v1) {
        s->device += ICONS * blit();
    } else {
        s->device = status.cost;
    }
    return 0;
}

static int32_t run(void)
{
    Sample s;
    Sample best;
    int32_t error = prepare();
    if (error) {
        return error;
    }
    for (uint32_t i = 0; i <= SAMPLES; i++) {
        error = frame(&s);
        if (error) {
            return error;
        }
        if (i == 1 || (i > 1 && s.total < best.total)) {
            best = s;
        }
    }
    OK(gfx_close());
    Print("gb fill %u copy %u expand %u line %u text %u\n", best.fill, best.copy, best.expand,
          best.line, best.text);
    Print("gb queue_begin %u add_avg %u submit %u present %u\n", best.begin, best.add / ICONS,
          best.submit, best.present);
    Print("gb before_present %u frame %u blanks %u device %u\n", best.work, best.total, best.blanks,
          best.device);
    return 0;
}

int32_t main(void)
{
    int32_t result = run();
    Print("gb end %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
