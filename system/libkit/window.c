/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"
#include "protocol.h"
#include "window_state.h"

#include <stdlib.h>
#include <string.h>

#define POLL_MAX 16
#define TICK_MS 250
#define KIT_RESIZE_WORD 0x0B /* the kind in the top byte of a resize word */
#define CELL_W 8 /* the desktop's cell, which sizes its windows */
#define CELL_H 16

static int32_t open_status; /* what kit_window_open last failed with, or 0 */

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
    kit_scope_all(kw);
}

/* The desktop rounds a window's opening body up to whole cells and does not tell the client, so the
 * image is asked for at that size: the body and the image then agree from the start. A desktop that
 * keeps no window without images, as V1's, opens one with them. */
KitWindow *kit_window_open(const char *title, int32_t w, int32_t h, int32_t min_w, int32_t min_h)
{
    KitWindow *kw = malloc(sizeof *kw);

    if (!kw) {
        open_status = KERR_NO_SPACE;
        return NULL;
    }
    memset(kw, 0, sizeof *kw);
    w = w > 0 ? (w + CELL_W - 1) / CELL_W * CELL_W : w;
    h = h > 0 ? (h + CELL_H - 1) / CELL_H * CELL_H : h;
    open_status = gui_open_drawable(&kw->gui, title, w, h, min_w, min_h);
    if (open_status == KERR_INVALID) {
        open_status = gui_open_kit(&kw->gui, title, w, h, min_w, min_h);
    }
    if (open_status != 0) {
        free(kw);
        return NULL;
    }
    open_status = kit_theme_load(&kw->gui, &kw->theme);
    if (open_status != 0) {
        gui_close(&kw->gui);
        free(kw);
        return NULL;
    }
    kw->tick = TimeMs();
    kit_window_damage(kw, whole(kw));
    return kw;
}

int32_t kit_window_open_status(void)
{
    return open_status;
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

/* Gives one object the event. Unless every object that consumed it and every owner it told said
 * what they changed (kit_damage), a consumed event damages the whole window; with always, so does
 * one that nothing consumed and nothing claimed. The object may be gone afterwards. */
static bool give(KitWindow *kw, KitObject *object, KitEvent *e, bool always)
{
    KitScope s;

    kit_scope_begin(&s, kw);
    bool consumed = kit_event(object, e);
    kit_scope_end(&s);
    if ((consumed || always) && (s.unclaimed || s.claims == 0)) {
        kit_window_damage(kw, whole(kw));
    }
    return consumed;
}

/* Gives the root an event. While a modal object is up it takes all input and the root sees none;
 * timer, focus and theme events reach the root and then the modal object. Returns whether the root
 * consumed the event. */
static bool deliver(KitWindow *kw, KitEvent *e)
{
    if (kw->modal && is_input(e->kind)) {
        give(kw, kw->modal, e, true);
        return false;
    }
    bool consumed = give(kw, kw->root, e, false);
    if (kw->modal) {
        give(kw, kw->modal, e, false);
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
    kw->shown.count = 0;
    kit_window_redraw(kw);
    return 0;
}

/* A theme event reloads the theme. When the desktop cannot give it, the previous theme stays, for
 * theme_check to find, and the window is redrawn all the same. */
static void theme_changed(KitWindow *kw, KitEvent *e)
{
    struct KitTheme fresh;

    if (kit_theme_ask(&kw->gui, &fresh, false) == 0) {
        kw->theme = fresh;
    }
    deliver(kw, e);
    kit_window_redraw(kw);
}

/* Handles one event word. A resize is only noted when later is set, for the caller to make once. An
 * expose, the desktop having lost the image drawn with lists, redraws the window and is the host's
 * alone. */
static int32_t handle(KitWindow *kw, uint32_t word, bool later)
{
    KitEvent e;

    if (word >> 24 == GUI_EVENT_EXPOSE >> 24) {
        kit_window_redraw(kw);
        return 0;
    }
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

    if (kit_theme_ask(&kw->gui, &now, false) == 0 && now.stamp != kw->theme.stamp) {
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
    kit_window_paint(kw);
    return kw->closing ? KERR_NOT_FOUND : 0;
}

bool kit_window_owed(const KitWindow *kw)
{
    return kw && (kw->want_w || kw->damage.count || kw->shown.count || kw->scrolls);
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
