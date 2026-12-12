/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gfxcore.h>
#include <cons32_scene2.h>
#include <cons32_text.h>
#include <kernel.h>
#include <stddef.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)
#define OK(call) CHECK((call) == CONS32_DEVICE_OK)
#define RUN(call)                                                                                  \
    do {                                                                                           \
        int error = (call);                                                                        \
        if (error) {                                                                               \
            return error;                                                                          \
        }                                                                                          \
    } while (0)

typedef struct {
    CoreResource input, vram;
    CoreView tiles, source, target;
    CoreProgram code;
    CoreBinding effect;
    SceneId scene;
    TextFont font;
    TextRun run;
} World;

static int views(CoreContext ctx, World *w)
{
    CoreSurface tiles = {0, 64, 1, 32, 4, CORE_INPUT, 0, 0};
    CoreSurface source = {0, 32, 1, 32, 8, CORE_VRAM, 0, 0};
    uint8_t data[32];
    uint32_t sent;
    memset(data, 0x10, sizeof(data));
    OK(core_upload(ctx, w->vram, 0, data, sizeof(data), &sent));
    CHECK(sent == sizeof(data));
    OK(core_view(ctx, w->input, &tiles, &w->tiles));
    OK(core_view(ctx, w->vram, &source, &w->source));
    OK(core_backbuffer(ctx, CORE_RASTER_BACK, &w->target));
    return 0;
}

static int prepare(CoreContext ctx, World *w)
{
    static const uint32_t keyed[] = {0x30000000, 0x40080000, 0, 0x5c000000};
    SceneConfig config = {0};
    Cons32SceneSprite sprite = {0, 0, 0, 1, 1, 0, 0};
    OK(core_alloc(ctx, CORE_VRAM, 32, 0, &w->vram));
    OK(core_alloc(ctx, CORE_INPUT, 32, 0, &w->input));
    RUN(views(ctx, w));
    config.tiles = w->tiles;
    config.tile_count = 1;
    config.sprite_count = 1;
    OK(scene_attach(ctx, &config, &w->scene));
    OK(scene_set_sprite(w->scene, 0, &sprite));
    OK(core_program(ctx, CORE_PP_V1, keyed, 2, &w->code));
    OK(core_bind(ctx, w->code, &w->effect));
    OK(scene_sprite_program(w->scene, w->effect));
    OK(text_open(ctx, NULL, 1, &w->font));
    OK(text_reserve(w->font, 1, &w->run));
    OK(text_set(w->run, (const uint8_t *)"A", 1));
    return 0;
}

static int record(CoreContext ctx, World *w, CoreFrame *frame)
{
    CoreInk ink = {1, 0, 0, 0};
    OK(core_begin(ctx, frame));
    OK(core_load(frame, w->tiles, w->source));
    OK(scene_render(frame, w->target, w->scene));
    OK(text_draw(frame, w->target, w->run, 16, 0, ink));
    return 0;
}

static int publish(CoreContext ctx, World *w, CoreFence *fence)
{
    CoreFrame frame;
    CoreStatus status;
    RUN(record(ctx, w, &frame));
    OK(core_submit(&frame, fence));
    OK(core_wait(ctx, *fence, CORE_PUBLISHED, 1000));
    OK(core_status(ctx, &status));
    CHECK(!status.refusal && status.uploaded_bytes == 64);
    return 0;
}

/* Type 9 subtypes 1 and 3 are the kernel's lent and returned notifications. */
static uint32_t graphics_event(void)
{
    for (;;) {
        int32_t event = GetEvent();
        if (event < 0 || ((uint32_t)event >> 24) == CONS32_EVENT_GRAPHICS) {
            return (uint32_t)event & 255u;
        }
    }
}

int test_borrower(void)
{
    CoreContext ctx;
    OK(core_open(CORE_640, 0, &ctx));
    TaskSleep(200);
    OK(core_close(ctx));
    return 0;
}

/* Keep both specialists frozen across the borrow. CONFLICT preserves the draft,
 * while LOST after return cancels it without accepting the pending upload. */
static int lend(CoreContext ctx, World *w, CoreFence old)
{
    CoreFrame frame;
    CoreFence rejected = 123;
    TextMask mask;
    CoreSurface info;
    RUN(record(ctx, w, &frame));
    OK(text_mask(&frame, w->run, &mask));
    CHECK(GraphicsLend(1) == 0);
    int32_t child = TaskRunWith("/BIN/GC", "borrower", TASK_INTERACTIVE, 0);
    CHECK(child > 0 && graphics_event() == 1);
    CHECK(core_submit(&frame, &rejected) == CONS32_DEVICE_CONFLICT);
    CHECK(core_restore(ctx) == CONS32_DEVICE_CONFLICT);
    CHECK(scene_set_position(w->scene, 0, 4, 0) == CONS32_DEVICE_BUSY);
    CHECK(text_set(w->run, NULL, 0) == CONS32_DEVICE_BUSY);
    CHECK(graphics_event() == 3 && TaskWait(child) == 0);
    CHECK(GraphicsLend(0) == 0);
    CHECK(core_submit(&frame, &rejected) == CONS32_DEVICE_LOST);
    CHECK(rejected == 123);
    CHECK(core_discard(&frame) == CONS32_DEVICE_INVALID);
    CHECK(core_view_info(ctx, mask.view, &info) == CONS32_DEVICE_INVALID);
    CHECK(core_wait(ctx, old, CORE_PUBLISHED, 0) == CONS32_DEVICE_LOST);
    OK(scene_set_position(w->scene, 0, 4, 0));
    OK(text_set(w->run, (const uint8_t *)"B", 1));
    return 0;
}

int test_epoch(CoreContext ctx)
{
    World w;
    CoreFence old, fresh;
    CoreSurface info;
    RUN(prepare(ctx, &w));
    RUN(publish(ctx, &w, &old));
    CoreList list;
    CoreFrame frame;
    OK(core_begin(ctx, &frame));
    OK(core_load(&frame, w.tiles, w.source));
    OK(core_compile(&frame, &list));
    OK(core_discard(&frame));
    RUN(lend(ctx, &w, old));
    OK(core_restore(ctx));
    CHECK(core_begin_list(ctx, list, &frame) == CONS32_DEVICE_INVALID);
    CHECK(core_wait(ctx, old, CORE_PUBLISHED, 0) == CONS32_DEVICE_LOST);
    CHECK(core_view_info(ctx, w.tiles, &info) == CONS32_DEVICE_INVALID);
    CHECK(core_bind_uniform(ctx, w.effect, 0, 0) == CONS32_DEVICE_INVALID);
    RUN(views(ctx, &w));
    OK(scene_rebind(w.scene, w.tiles, NULL, 0));
    OK(core_bind(ctx, w.code, &w.effect));
    OK(scene_sprite_program(w.scene, w.effect));
    RUN(publish(ctx, &w, &fresh));
    CHECK(fresh != old);
    OK(text_release(w.run));
    OK(text_close(w.font));
    OK(scene_detach(w.scene));
    OK(core_drop_binding(ctx, w.effect));
    OK(core_drop_program(ctx, w.code));
    OK(core_drop_view(ctx, w.target));
    OK(core_release(ctx, w.vram));
    OK(core_release(ctx, w.input));
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
