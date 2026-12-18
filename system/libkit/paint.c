/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"
#include "window_state.h"

#include <string.h>

#include "../drawlist/drawlist.h"
#include "protocol.h"

/* Drawing a window's image, and scrolling part of it by moving the pixels already drawn: in pixels
 * into the writable page, and with lists by recording commands for the desktop to run. */
#define LIST_WORDS ((int32_t)(GUI_DRAW_BYTES / 4))

static KitRect meet(KitRect a, KitRect b)
{
    int32_t x0 = a.x > b.x ? a.x : b.x;
    int32_t y0 = a.y > b.y ? a.y : b.y;
    int32_t x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    int32_t y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;

    if (x1 <= x0 || y1 <= y0) {
        return (KitRect){0, 0, 0, 0};
    }
    return (KitRect){x0, y0, x1 - x0, y1 - y0};
}

/* Damage already marked within r was to be drawn where its pixels were, which the scroll moves:
 * it is marked again where they go, and kept where it was. */
static void shift_damage(KitDamage *d, KitRect r, int32_t dy)
{
    KitRect moved[KIT_DAMAGE_MAX];
    int32_t count = 0;

    for (int32_t i = 0; i < d->count; i++) {
        KitRect m = meet(d->rect[i], r);
        m.y += dy;
        m = meet(m, r);
        if (m.w > 0) {
            moved[count++] = m;
        }
    }
    for (int32_t i = 0; i < count; i++) {
        kit_damage_add(d, moved[i]);
    }
}

/* Moves the rows of r by dy, from the far end first so that none is overwritten before it moves. */
static void shift_pixels(uint8_t *pixels, int32_t stride, KitRect r, int32_t dy)
{
    int32_t rows = r.h - (dy < 0 ? -dy : dy);
    int32_t first = dy < 0 ? r.y : r.y + r.h - 1;
    int32_t step = dy < 0 ? 1 : -1;

    for (int32_t i = 0, y = first; i < rows; i++, y += step) {
        memcpy(pixels + y * stride + r.x, pixels + (y - dy) * stride + r.x, (size_t)r.w);
    }
}

/* Whether something drawn over the root, whose pixels must not move with it, lies over r. */
static bool covered(const KitWindow *kw, KitRect r)
{
    return kw->modal || (kw->overlay && meet(kw->overlay->area, r).w > 0);
}

static bool lists(const KitWindow *kw)
{
    return kw->mode != KIT_DRAW_PIXELS;
}

/* In pixels the page's rows move now; with lists the scroll is queued for the step's list, and a
 * scroll past the queue's 4 damages r instead. */
void kit_window_scroll(KitWindow *kw, KitRect r, int32_t dy)
{
    if (!kw) {
        return;
    }
    r = meet(r, (KitRect){0, 0, kw->gui.width, kw->gui.height});
    int32_t far = dy < 0 ? -dy : dy;
    uint8_t *pixels = gui_pixels(&kw->gui);

    if (r.w == 0 || dy == 0) {
        return;
    }
    if (!pixels || far >= r.h || covered(kw, r) || (lists(kw) && kw->scrolls == KIT_SCROLLS)) {
        kit_window_damage(kw, r);
        return;
    }
    shift_damage(&kw->damage, r, dy);
    if (lists(kw)) {
        kw->scroll[kw->scrolls++] = (KitScrollMove){r, dy};
    } else {
        shift_pixels(pixels, kw->gui.width, r, dy);
        kit_damage_add(&kw->shown, r);
    }
    kit_window_damage(kw, (KitRect){r.x, dy > 0 ? r.y : r.y + r.h - far, r.w, far});
}

void kit_window_redraw(KitWindow *kw)
{
    kw->scrolls = 0;
    kit_window_damage(kw, (KitRect){0, 0, kw->gui.width, kw->gui.height});
}

void kit_window_draw_mode(KitWindow *kw, int32_t mode)
{
    if (kw && (mode == KIT_DRAW_LISTS || mode == KIT_DRAW_PIXELS)) {
        kw->mode = mode;
        kw->shown.count = 0;
        kit_window_redraw(kw);
    }
}

void kit_window_drawer(KitWindow *kw, KitDrawer drawer)
{
    if (kw) {
        kw->drawer = drawer;
    }
}

/* One damaged rectangle: the face, then the root, the modal object and the overlay over it, clipped
 * to the rectangle. */
static void draw_rect(KitWindow *kw, KitCanvas *canvas)
{
    kit_fill(canvas, canvas->clip, KIT_ROLE_FACE);
    kit_draw_child(kw->root, canvas);
    kit_draw(kw->modal, canvas);
    kit_draw(kw->overlay, canvas);
}

/* Each damaged rectangle in turn is drawn into the page. Then the damaged and the scrolled parts, as
 * one set so that none is copied twice, go to the front. A part the desktop did not take is
 * presented again at the next step; the writable page already holds it. */
static void paint_pixels(KitWindow *kw, uint8_t *pixels)
{
    KitDamage shown = kw->shown;

    for (int32_t i = 0; i < kw->damage.count; i++) {
        KitRect d = kw->damage.rect[i];
        KitCanvas canvas = {pixels, kw->gui.width, kw->gui.height, d, &kw->theme, kw, NULL, false};
        draw_rect(kw, &canvas);
        kit_damage_add(&shown, d);
    }
    kw->damage.count = 0;
    kw->shown.count = 0;
    for (int32_t i = 0; i < shown.count; i++) {
        KitRect r = shown.rect[i];
        if (gui_present_rect(&kw->gui, r.x, r.y, r.w, r.h) != 0) {
            kit_damage_add(&kw->shown, r);
        }
    }
}

/* A step with lists: the list being recorded, and how many lists the desktop took. One list is
 * recorded at a time (kit.h), into one static buffer, as a step is never interrupted. */
static uint32_t list_words[LIST_WORDS];

typedef struct {
    KitWindow *kw;
    uint8_t *pixels;
    DlList list;
    int32_t sent;
} Step;

/* Sends the list and empties it. The first answer settles the mode: a desktop that refuses the first
 * list knows no lists, and the window draws in pixels from then on. */
static bool send(Step *s, bool continues)
{
    KitWindow *kw = s->kw;
    int32_t status = (kw->drawer ? kw->drawer : gui_draw)(&kw->gui, s->list.words, s->list.count, continues);

    s->list.count = 0;
    kit_record_forget();
    if (status == KERR_INVALID && kw->mode == KIT_DRAW_UNKNOWN) {
        kw->mode = KIT_DRAW_PIXELS;
    } else if (status == 0) {
        kw->mode = KIT_DRAW_LISTS;
        s->sent++;
    }
    return status == 0;
}

/* A rectangle that will not fit in an empty list, which is one row by now: drawn into the page and
 * recorded as its pixels. The PIXELS reads the page when the list runs, so an icon recorded later in
 * the same list over that row, which prefills its bounds with the key, would leave key bytes in it. */
static bool put_pixels(Step *s, KitRect d)
{
    KitWindow *kw = s->kw;
    KitCanvas canvas = {s->pixels, kw->gui.width, kw->gui.height, d, &kw->theme, kw, NULL, false};

    draw_rect(kw, &canvas);
    canvas.list = &s->list;
    kit_canvas_pixels(&canvas, d, false);
    return !canvas.overflow;
}

/* Records d. When it does not fit, the list goes without it, marked to continue, and d is recorded
 * again into the emptied list; one that does not fit an empty list either is split in half by
 * height. False once a list was not taken. */
static bool put(Step *s, KitRect d)
{
    KitWindow *kw = s->kw;
    KitCanvas canvas = {s->pixels, kw->gui.width, kw->gui.height, d, &kw->theme, kw, &s->list, false};
    int32_t mark = s->list.count;

    draw_rect(kw, &canvas);
    if (!canvas.overflow) {
        return true;
    }
    s->list.count = mark;
    if (mark > 0) {
        return send(s, true) && put(s, d);
    }
    if (d.h < 2) {
        return put_pixels(s, d);
    }
    int32_t half = d.h / 2;
    return put(s, (KitRect){d.x, d.y, d.w, half}) && put(s, (KitRect){d.x, d.y + half, d.w, d.h - half});
}

/* The rows of m.r that stay in view, moved by m.dy. Four of them always fit in the empty list. */
static void copy_scroll(DlList *list, KitScrollMove m)
{
    int32_t far = m.dy < 0 ? -m.dy : m.dy;
    int32_t from = m.dy < 0 ? m.r.y + far : m.r.y;
    int32_t to = m.dy < 0 ? m.r.y : m.r.y + m.dy;

    dl_copy(list, m.r.x, from, m.r.w, m.r.h - far, m.r.x, to);
}

/* The queued scrolls as COPYs, then each damaged rectangle as its CLIP, face FILL and the objects'
 * commands, in as many lists as it takes. On a failure the damage stays for the next step, as do the
 * scrolls unless a list holding them was taken. */
static void paint_lists(KitWindow *kw, uint8_t *pixels)
{
    Step s = {kw, pixels, {list_words, LIST_WORDS, 0}, 0};
    KitDamage todo = kw->damage;
    bool ok = true;

    kit_record_forget();
    for (int32_t i = 0; i < kw->scrolls; i++) {
        copy_scroll(&s.list, kw->scroll[i]);
    }
    for (int32_t i = 0; ok && i < todo.count; i++) {
        ok = put(&s, todo.rect[i]);
    }
    if (ok && (s.list.count > 0 || s.sent > 0)) {
        ok = send(&s, false);
    }
    kw->damage.count = 0;
    if (ok || s.sent > 0) {
        kw->scrolls = 0;
    }
    for (int32_t i = 0; !ok && i < todo.count; i++) {
        kit_damage_add(&kw->damage, todo.rect[i]);
    }
}

/* With lists until the desktop refuses the first, which puts the window in pixels, drawn whole at
 * once. */
void kit_window_paint(KitWindow *kw)
{
    uint8_t *pixels = gui_pixels(&kw->gui);

    if (!pixels) {
        return;
    }
    if (lists(kw)) {
        paint_lists(kw, pixels);
        if (lists(kw)) {
            return;
        }
        kit_window_redraw(kw);
    }
    paint_pixels(kw, pixels);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
