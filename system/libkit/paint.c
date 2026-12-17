/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"
#include "window_state.h"

#include <string.h>

/* Drawing a window's image, and scrolling part of it by moving the pixels already drawn. */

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
    if (!pixels || far >= r.h || covered(kw, r)) {
        kit_window_damage(kw, r);
        return;
    }
    shift_damage(&kw->damage, r, dy);
    shift_pixels(pixels, kw->gui.width, r, dy);
    kit_window_damage(kw, (KitRect){r.x, dy > 0 ? r.y : r.y + r.h - far, r.w, far});
    kit_damage_add(&kw->shown, r);
}

/* Each damaged rectangle in turn: fills it with the face, draws the root, the modal object and
 * then the overlay over it, clipped to the rectangle. Then the damaged and the scrolled parts, as
 * one set so that none is copied twice, go to the front. A part the desktop did not take is
 * presented again at the next step; the writable page already holds it. */
void kit_window_paint(KitWindow *kw)
{
    uint8_t *pixels = gui_pixels(&kw->gui);
    KitDamage shown = kw->shown;

    if (!pixels) {
        return;
    }
    for (int32_t i = 0; i < kw->damage.count; i++) {
        KitRect d = kw->damage.rect[i];
        KitCanvas canvas = {pixels, kw->gui.width, kw->gui.height, d, &kw->theme, kw, NULL, false};
        kit_fill(&canvas, d, KIT_ROLE_FACE);
        kit_draw_child(kw->root, &canvas);
        kit_draw(kw->modal, &canvas);
        kit_draw(kw->overlay, &canvas);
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

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
