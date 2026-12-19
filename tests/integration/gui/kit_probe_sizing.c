// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* The window host under resizes and theme changes, a desktop client. The probe's own window is fed
 * event words through kit_window_input and kit_window_inputs. */

#define SHM_SLOTS 32 /* kernel.h: a shared handle is its create count times this, plus a slot */

static int draws;
static int themes;

static void counter_draw(KitObject *self, KitCanvas *canvas)
{
    draws++;
    kit_fill(canvas, self->area, (uint8_t)self->flags);
}

static bool counter_event(KitObject *self, const KitEvent *e)
{
    (void)self;
    themes += e->kind == KIT_EV_THEME;
    return false;
}

static const KitClassTable counter_class = {KIT_OBJECT_V1, "SizeCounter", sizeof(KitObject), 0, 0, 0, 0,
                                            counter_draw,  counter_event,  0,                0};

static uint32_t resize_word(int32_t w, int32_t h)
{
    return 0x0B000000u | (uint32_t)h << 11 | (uint32_t)w;
}

static KitWindow *opened(const char *name, int32_t w, int32_t h)
{
    KitWindow *kw = kit_window_open("Sizing", w, h, 320, 200);
    KitObject *root = kit_create("SizeCounter", 0, 0, 0);

    if (!kw || !root) {
        report(name, false, "kit_window_open or the class");
        return NULL;
    }
    /* The checks read the writable page, which holds the image only in pixels. */
    kit_window_draw_mode(kw, KIT_DRAW_PIXELS);
    kit_window_root(kw, root);
    kit_window_step(kw);
    draws = 0;
    themes = 0;
    return kw;
}

/* Creates a throwaway range, and so tells how many ranges were created since the last such call. */
static int32_t creates(void)
{
    int32_t handle = ShmCreate(16);

    ShmClose(handle);
    return handle / SHM_SLOTS;
}

static void check_open_rounded(void)
{
    KitWindow *kw = opened("open_rounded", 396, 300);
    GuiWindow *g = kw ? kit_window_gui(kw) : NULL;
    uint32_t event;
    bool ok = g && g->width == 400 && g->height == 304;

    if (!kw) {
        return;
    }
    for (int i = 0; i < 20; i++) {
        kit_window_step(kw);
        TaskSleep(10);
    }
    ok = ok && gui_poll(g, &event) == 0;
    kit_window_close(kw);
    report("open_rounded", ok, "the image is not the cell rounded size, or an event came");
}

static void check_resize_storm(void)
{
    KitWindow *kw = opened("resize_storm", 400, 304);
    uint32_t words[10];
    GuiWindow *g = kw ? kit_window_gui(kw) : NULL;

    if (!kw) {
        return;
    }
    for (int i = 0; i < 10; i++) {
        words[i] = resize_word(320 + 8 * i, 208 + 16 * i);
    }
    int32_t before = creates();
    int32_t status = kit_window_inputs(kw, words, 10);
    int32_t made = creates() - before - 1;
    kit_window_step(kw);
    bool ok = status == 0 && made == 1 && g->width == 392 && g->height == 352;
    kit_window_close(kw);
    report("resize_storm", ok, "not exactly one image, at the last size");
}

/* A row of two fixed children of 250 pixels, which cannot fit the least window of 320 wide, and one
 * that takes the rest. Every pixel of the image belongs to one of the three. */
static KitObject *wide_row(KitWindow *kw, KitObject *out[3])
{
    KitObject *row = kit_create("Stack", 0, 0, 0);
    static const uint32_t roles[3] = {KIT_ROLE_GO, KIT_ROLE_STOP, KIT_ROLE_PANE};

    for (int i = 0; i < 3; i++) {
        out[i] = kit_create("SizeCounter", 0, 0, 0);
        out[i]->flags = roles[i];
        kit_stack_add(row, out[i], i < 2 ? 250 : 0);
    }
    kit_window_root(kw, row);
    kit_window_step(kw);
    draws = 0;
    return row;
}

/* Whether the image has its size and the three roles and nothing else on every pixel. */
static bool image_covered(KitWindow *kw, int32_t w, int32_t h)
{
    GuiWindow *g = kit_window_gui(kw);
    const uint8_t *role = kit_window_theme(kw)->role;
    uint8_t *pixels = gui_pixels(g);
    int32_t stray = 0;

    if (!pixels || g->width != w || g->height != h) {
        return false;
    }
    for (int32_t i = 0; i < w * h; i++) {
        stray += pixels[i] != role[KIT_ROLE_GO] && pixels[i] != role[KIT_ROLE_STOP] &&
                 pixels[i] != role[KIT_ROLE_PANE];
    }
    return stray == 0;
}

/* The third child has no room at the least size and is not drawn then: two draws, then three each.
 * The least size, then a zoom with a theme change in the same poll, then the restore: the image
 * always has its new size, is drawn once, holds nothing that is not a child's, and the restored
 * layout fills the restored size. */
static void check_theme_mid_resize(void)
{
    KitWindow *kw = opened("theme_mid_resize", 400, 304);
    KitObject *c[3];
    uint32_t least[1] = {resize_word(320, 208)};
    uint32_t zoom[2] = {resize_word(1024, 688), 0x0C000000u};
    uint32_t back[3] = {0x0C000000u, resize_word(640, 400), 0x0C000000u};

    if (!kw) {
        return;
    }
    KitObject *row = wide_row(kw, c);
    kit_window_inputs(kw, least, 1);
    kit_window_step(kw);
    bool ok = image_covered(kw, 320, 208) && row->area.w == 320 && row->area.h == 208 && draws == 2;
    kit_window_inputs(kw, zoom, 2);
    kit_window_step(kw);
    ok = ok && image_covered(kw, 1024, 688) && c[2]->area.x + c[2]->area.w == 1024 && draws == 5;
    kit_window_inputs(kw, back, 3);
    kit_window_step(kw);
    ok = ok && image_covered(kw, 640, 400) && c[2]->area.x == 500 && c[2]->area.w == 140 &&
         c[2]->area.h == 400 && draws == 8 && themes == 9;
    kit_window_close(kw);
    report("theme_mid_resize", ok, "image, layout, or draw count after the least size, a zoom or the restore");
}

/* The desktop cannot answer a theme change: the load itself fails, the window keeps the roles it
 * had, and it still gets the event and redraws. */
static void check_theme_failure(void)
{
    KitWindow *kw = opened("theme_failure", 400, 304);
    GuiWindow *g = kw ? kit_window_gui(kw) : NULL;
    struct KitTheme probe;

    if (!kw) {
        return;
    }
    struct KitTheme before = *kit_window_theme(kw);
    int32_t service = g->service;
    g->service = 0x7FFF;
    bool failed = kit_theme_load(g, &probe) != 0;
    kit_window_input(kw, 0x0C000000u);
    g->service = service;
    kit_window_step(kw);
    const struct KitTheme *t = kit_window_theme(kw);
    bool kept = memcmp(t->role, before.role, KIT_ROLES) == 0 && t->stamp == before.stamp;
    kit_window_close(kw);
    report("theme_failure", failed && kept && themes == 1 && draws == 1, "load succeeded, theme changed, or no redraw");
}

static int resizes;
static int busy_left;

/* gui_resize that says KERR_BUSY for the next busy_left calls. */
static int32_t busy_resizer(GuiWindow *w, int32_t width, int32_t height)
{
    resizes++;
    if (busy_left > 0) {
        busy_left--;
        return KERR_BUSY;
    }
    return gui_resize(w, width, height);
}

/* The desktop's KERR_BUSY leaves the old image in use and the resize pending: the next step makes it
 * at the size asked for, a newer size replaces the pending one, and a step tries once, not twice. */
static void check_resize_retry(void)
{
    KitWindow *kw = opened("resize_retry", 400, 304);
    GuiWindow *g = kw ? kit_window_gui(kw) : NULL;
    uint32_t batch[2] = {resize_word(480, 320), resize_word(560, 336)};

    if (!kw) {
        return;
    }
    kit_window_resizer(kw, busy_resizer);
    resizes = 0;
    busy_left = 1;
    bool ok = kit_window_input(kw, resize_word(480, 320)) == KERR_BUSY && g->width == 400 && resizes == 1;
    ok = ok && kit_window_owed(kw); /* the refused resize is owed to the next step */
    kit_window_step(kw);
    ok = ok && resizes == 2 && g->width == 480 && g->height == 320 && draws >= 1 && !kit_window_owed(kw);
    kit_window_step(kw);
    ok = ok && resizes == 2;
    busy_left = 3;
    resizes = 0;
    ok = ok && kit_window_inputs(kw, batch, 2) == KERR_BUSY && resizes == 1 && g->width == 480;
    kit_window_step(kw);
    ok = ok && resizes == 2;
    busy_left = 0;
    kit_window_step(kw);
    ok = ok && resizes == 3 && g->width == 560 && g->height == 336;
    kit_window_damage(kw, (KitRect){0, 0, 8, 8});
    ok = ok && kit_window_owed(kw); /* damage is owed until a step draws it */
    kit_window_step(kw);
    ok = ok && !kit_window_owed(kw);
    report("resize_retry", ok, "BUSY did not keep the resize pending, owed, or it was tried twice");
    ok = kit_window_input(kw, resize_word(1028, 320)) == KERR_INVALID;
    kit_window_resizer(kw, 0);
    kit_window_step(kw);
    ok = ok && g->width == 560 && g->height == 336;
    kit_window_close(kw);
    report("resize_invalid", ok, "an invalid size was kept or changed the image");
}

int check_sizing(void)
{
    if (!kit_register(&counter_class)) {
        report("open_rounded", false, "class");
        return 1;
    }
    check_open_rounded();
    check_resize_storm();
    check_theme_mid_resize();
    check_resize_retry();
    check_theme_failure();
    Print("SIZING DONE\n");
    return 0;
}
