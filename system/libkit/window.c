/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <stdlib.h>
#include <string.h>

#define POLL_MAX 16
#define TICK_MS 250
#define KIT_RESIZE_WORD 0x0B /* the kind in the top byte of a resize word */
#define CELL_W 8 /* the desktop's cell, which sizes its windows */
#define CELL_H 16

/* The host draws into the writable page and presents with gui_present_rect alone, which copies to
 * the front without swapping pages, so the writable page always holds the whole current image and
 * a step need only draw what was damaged. */
struct KitWindow {
    GuiWindow gui;
    struct KitTheme theme;
    KitObject *root;
    KitObject *overlay;
    KitObject *overlay_owner;
    KitObject *modal; /* takes every input event while it is set */
    KitObject *modal_owner;
    KitDamage damage; /* what the next step draws */
    bool scoped;      /* the event being handled damaged what it changed itself */
    int32_t px, py; /* the pointer, from the last motion */
    uint32_t tick;  /* TimeMs at the last timer tick */
    int32_t want_w; /* a resize still to make, or 0 */
    int32_t want_h;
    KitResizer resizer; /* gui_resize unless a test put another */
    KitMenu *menu;      /* the menu tree last sent, or null */
    bool closing;       /* the root left a close request to the host */
};

static KitRect whole(const KitWindow *kw)
{
    return (KitRect){0, 0, kw->gui.width, kw->gui.height};
}

void kit_window_damage(KitWindow *kw, KitRect r)
{
    if (!kw) {
        return;
    }
    int32_t x0 = r.x < 0 ? 0 : r.x;
    int32_t y0 = r.y < 0 ? 0 : r.y;
    int32_t x1 = r.x + r.w > kw->gui.width ? kw->gui.width : r.x + r.w;
    int32_t y1 = r.y + r.h > kw->gui.height ? kw->gui.height : r.y + r.h;

    if (x1 > x0 && y1 > y0) {
        kit_damage_add(&kw->damage, (KitRect){x0, y0, x1 - x0, y1 - y0});
    }
}

void kit_window_scoped(KitWindow *kw)
{
    if (kw) {
        kw->scoped = true;
    }
}

/* The desktop rounds a window's opening body up to whole cells and does not tell the client, so the
 * image is asked for at that size: the body and the image then agree from the start. */
KitWindow *kit_window_open(const char *title, int32_t w, int32_t h, int32_t min_w, int32_t min_h)
{
    KitWindow *kw = malloc(sizeof *kw);

    if (!kw) {
        return NULL;
    }
    memset(kw, 0, sizeof *kw);
    w = w > 0 ? (w + CELL_W - 1) / CELL_W * CELL_W : w;
    h = h > 0 ? (h + CELL_H - 1) / CELL_H * CELL_H : h;
    if (gui_open_kit(&kw->gui, title, w, h, min_w, min_h) != 0) {
        free(kw);
        return NULL;
    }
    if (kit_theme_load(&kw->gui, &kw->theme) != 0) {
        gui_close(&kw->gui);
        free(kw);
        return NULL;
    }
    kw->tick = TimeMs();
    kit_window_damage(kw, whole(kw));
    return kw;
}

void kit_window_resizer(KitWindow *kw, KitResizer resizer)
{
    if (kw) {
        kw->resizer = resizer;
    }
}

void kit_window_overlay(KitWindow *kw, KitObject *owner, KitObject *overlay)
{
    if (!kw) {
        return;
    }
    if (overlay) {
        kw->overlay = overlay;
        kw->overlay_owner = owner;
    } else if (kw->overlay_owner == owner) {
        kw->overlay = NULL;
        kw->overlay_owner = NULL;
    }
}

void kit_window_modal(KitWindow *kw, KitObject *owner, KitObject *modal)
{
    if (!kw) {
        return;
    }
    if (modal) {
        kw->modal = modal;
        kw->modal_owner = owner;
        kit_place(modal, whole(kw));
    } else if (kw->modal_owner == owner) {
        kw->modal = NULL;
        kw->modal_owner = NULL;
    }
    kit_window_damage(kw, whole(kw));
}

void kit_window_root(KitWindow *kw, KitObject *root)
{
    if (!kw) {
        return;
    }
    if (kw->root != root) {
        kit_destroy(kw->root);
        kw->overlay = NULL;
        kw->overlay_owner = NULL;
    }
    kw->root = root;
    kit_place(root, whole(kw));
    kit_window_damage(kw, whole(kw));
}

static bool is_input(KitEventKind kind)
{
    return kind == KIT_EV_MOTION || kind == KIT_EV_BUTTON || kind == KIT_EV_KEY || kind == KIT_EV_CHAR ||
           kind == KIT_EV_WHEEL || kind == KIT_EV_MENU;
}

/* After an object handled an event: unless it damaged what it changed itself (kit_window_scoped),
 * a consumed event damages the whole window, as the host cannot tell which object changed. */
static bool settle(KitWindow *kw, bool consumed)
{
    if (consumed && !kw->scoped) {
        kit_window_damage(kw, whole(kw));
    }
    kw->scoped = false;
    return consumed;
}

/* Gives the root an event. While a modal object is up it takes all input and the root sees none;
 * timer, focus and theme events reach the root and then the modal object. The modal object may be
 * destroyed by what it is told, so nothing here touches it afterwards. Returns whether the root
 * consumed the event. */
static bool deliver(KitWindow *kw, KitEvent *e)
{
    bool consumed;

    kw->scoped = false;
    if (kw->modal && is_input(e->kind)) {
        kit_event(kw->modal, e);
        settle(kw, true);
        return false;
    }
    consumed = settle(kw, kit_event(kw->root, e));
    if (kw->modal) {
        settle(kw, kit_event(kw->modal, e));
    }
    return consumed;
}

/* Makes the pending resize. On a failure that a later try can mend, such as KERR_BUSY while the
 * desktop still releases the last image, it stays pending for the next step. */
static int32_t resize(KitWindow *kw)
{
    int32_t status = (kw->resizer ? kw->resizer : gui_resize)(&kw->gui, kw->want_w, kw->want_h);

    if (status == KERR_INVALID) {
        kw->want_w = 0;
        kw->want_h = 0;
    }
    if (status != 0) {
        return status;
    }
    kw->want_w = 0;
    kw->want_h = 0;
    kit_place(kw->root, whole(kw));
    kit_place(kw->modal, whole(kw));
    kw->damage.count = 0;
    kit_window_damage(kw, whole(kw));
    return 0;
}

/* A theme event reloads the theme. When the desktop cannot give it, the previous theme stays and
 * the window is redrawn all the same. */
static void theme_changed(KitWindow *kw, KitEvent *e)
{
    struct KitTheme fresh;

    if (kit_theme_load(&kw->gui, &fresh) == 0) {
        kw->theme = fresh;
    }
    deliver(kw, e);
    kit_window_damage(kw, whole(kw));
}

/* Handles one event word. A resize is only noted when later is set, for the caller to make once. */
static int32_t handle(KitWindow *kw, uint32_t word, bool later)
{
    KitEvent e;

    if (!kit_decode(word, &e)) {
        return 0;
    }
    switch (e.kind) {
    case KIT_EV_RESIZE:
        kw->want_w = e.x;
        kw->want_h = e.y;
        return later ? 0 : resize(kw);
    case KIT_EV_THEME:
        theme_changed(kw, &e);
        return 0;
    case KIT_EV_CLOSE:
        kw->closing = kw->closing || !deliver(kw, &e);
        return 0;
    case KIT_EV_MOTION:
        kw->px = e.x;
        kw->py = e.y;
        break;
    case KIT_EV_BUTTON:
    case KIT_EV_WHEEL:
        e.x = kw->px;
        e.y = kw->py;
        break;
    default:
        break;
    }
    deliver(kw, &e);
    return 0;
}

int32_t kit_window_input(KitWindow *kw, uint32_t word)
{
    return kw ? handle(kw, word, false) : 0;
}

/* The words of one poll: resizes are noted as they come and made once at the end, at the last size,
 * so that a drag's burst of events costs one new image. */
int32_t kit_window_inputs(KitWindow *kw, const uint32_t *words, int32_t count)
{
    bool sized = false;

    if (!kw) {
        return 0;
    }
    for (int32_t i = 0; i < count; i++) {
        sized = sized || (words[i] >> 24) == KIT_RESIZE_WORD;
        handle(kw, words[i], true);
    }
    return sized && kw->want_w ? resize(kw) : 0;
}

/* A theme event that never arrived, as when the window's port was full at the switch, shows as a
 * new stamp, which each timer tick asks the desktop for. */
static void theme_check(KitWindow *kw)
{
    struct KitTheme now;
    KitEvent e = {KIT_EV_THEME, 0, 0, 0, false};

    if (kit_theme_load(&kw->gui, &now) == 0 && now.stamp != kw->theme.stamp) {
        theme_changed(kw, &e);
    }
}

static void tick(KitWindow *kw)
{
    uint32_t now = TimeMs();
    KitEvent e = {KIT_EV_TIMER, 0, 0, 0, false};

    if (now - kw->tick >= TICK_MS) {
        kw->tick = now;
        theme_check(kw);
        deliver(kw, &e);
    }
}

/* Each damaged rectangle in turn: fills it with the face, draws the root, the modal object and
 * then the overlay over it, clipped to the rectangle, and copies that part to the front. A
 * rectangle the desktop did not take stays damaged for the next step. */
static void draw(KitWindow *kw)
{
    uint8_t *pixels = gui_pixels(&kw->gui);
    KitDamage left = {{{0, 0, 0, 0}}, 0};

    if (!pixels) {
        return;
    }
    for (int32_t i = 0; i < kw->damage.count; i++) {
        KitRect d = kw->damage.rect[i];
        KitCanvas canvas = {pixels, kw->gui.width, kw->gui.height, d, &kw->theme, kw};
        kit_fill(&canvas, d, KIT_ROLE_FACE);
        kit_draw_child(kw->root, &canvas);
        kit_draw(kw->modal, &canvas);
        kit_draw(kw->overlay, &canvas);
        if (gui_present_rect(&kw->gui, d.x, d.y, d.w, d.h) != 0) {
            kit_damage_add(&left, d);
        }
    }
    kw->damage = left;
}

int32_t kit_window_step(KitWindow *kw)
{
    uint32_t words[POLL_MAX];
    int32_t count = 0;

    if (!kw) {
        return KERR_INVALID;
    }
    if (kw->want_w) {
        resize(kw);
    }
    while (count < POLL_MAX) {
        int32_t got = gui_poll(&kw->gui, &words[count]);
        if (got < 0) {
            kit_window_inputs(kw, words, count);
            return got;
        }
        if (got == 0) {
            break;
        }
        count++;
    }
    kit_window_inputs(kw, words, count);
    tick(kw);
    draw(kw);
    return kw->closing ? KERR_NOT_FOUND : 0;
}

KitMenu *kit_window_menu(KitWindow *kw)
{
    return kw ? kw->menu : NULL;
}

void kit_window_keep_menu(KitWindow *kw, KitMenu *m)
{
    if (kw && kw->menu != m) {
        kit_menu_free(kw->menu);
        kw->menu = m;
    }
}

const struct KitTheme *kit_window_theme(KitWindow *kw)
{
    return kw ? &kw->theme : NULL;
}

GuiWindow *kit_window_gui(KitWindow *kw)
{
    return kw ? &kw->gui : NULL;
}

void kit_window_close(KitWindow *kw)
{
    if (!kw) {
        return;
    }
    kit_destroy(kw->modal);
    kit_destroy(kw->root);
    kit_menu_free(kw->menu);
    gui_close(&kw->gui);
    free(kw);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
