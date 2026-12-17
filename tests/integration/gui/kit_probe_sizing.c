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
    kit_fill(canvas, self->area, KIT_ROLE_GO);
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

static void check_theme_mid_resize(void)
{
    KitWindow *kw = opened("theme_mid_resize", 400, 304);
    GuiWindow *g = kw ? kit_window_gui(kw) : NULL;
    uint32_t words[2] = {resize_word(480, 320), 0x0C000000u};

    if (!kw) {
        return;
    }
    kit_window_inputs(kw, words, 2);
    kit_window_step(kw);
    uint8_t *pixels = gui_pixels(g);
    uint8_t go = kit_window_theme(kw)->role[KIT_ROLE_GO];
    bool filled = pixels && pixels[0] == go && pixels[g->width * g->height - 1] == go;
    bool ok = g->width == 480 && g->height == 320 && draws == 1 && themes == 1 && filled;
    kit_window_close(kw);
    report("theme_mid_resize", ok, "drawn not once, at the new size, or no theme event");
}

/* A theme event that the desktop cannot answer keeps the roles the window had and still redraws.
 * The probe points the window at a service that does not exist for the length of the event. */
static void check_theme_failure(void)
{
    KitWindow *kw = opened("theme_failure", 400, 304);
    GuiWindow *g = kw ? kit_window_gui(kw) : NULL;

    if (!kw) {
        return;
    }
    struct KitTheme before = *kit_window_theme(kw);
    int32_t service = g->service;
    g->service = 0x7FFF;
    kit_window_input(kw, 0x0C000000u);
    g->service = service;
    kit_window_step(kw);
    const struct KitTheme *t = kit_window_theme(kw);
    bool ok = memcmp(t->role, before.role, KIT_ROLES) == 0 && t->stamp == before.stamp && themes == 1;
    ok = ok && draws == 1;
    kit_window_close(kw);
    report("theme_failure", ok, "the theme changed, or no theme event, or no redraw");
}

/* A resize that fails for a reason that a later try can mend stays pending and is made at the next
 * step. The desktop's KERR_BUSY, while it still releases the last image, cannot be had on demand, so
 * the probe takes the shared memory slots all, which fails gui_resize the same way, and frees them
 * again. A size that can never be had is dropped at once. */
static void check_resize_retry(void)
{
    KitWindow *kw = opened("resize_retry", 400, 304);
    GuiWindow *g = kw ? kit_window_gui(kw) : NULL;
    int32_t held[2 * SHM_SLOTS];
    int32_t n = 0;
    int32_t handle;

    if (!kw) {
        return;
    }
    while (n < 2 * SHM_SLOTS && (handle = ShmCreate(16)) >= 0) {
        held[n++] = handle;
    }
    int32_t status = kit_window_input(kw, resize_word(480, 320));
    bool ok = status != 0 && status != KERR_INVALID && g->width == 400 && g->height == 304;
    while (n > 0) {
        ShmClose(held[--n]);
    }
    kit_window_step(kw);
    ok = ok && g->width == 480 && g->height == 320 && draws >= 1;
    report("resize_retry", ok, "a failed resize was not made again");
    status = kit_window_input(kw, resize_word(1028, 320));
    kit_window_step(kw);
    ok = status == KERR_INVALID && g->width == 480 && g->height == 320;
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
