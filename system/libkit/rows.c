// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

void kit_click_reset(KitClick *c)
{
    c->row = -1;
    c->ticks = 0;
}

bool kit_click_press(KitClick *c, int32_t row)
{
    bool twice = c->row == row && c->ticks <= 1;

    c->row = twice ? -1 : row;
    c->ticks = 0;
    return twice;
}

void kit_click_tick(KitClick *c)
{
    if (c->ticks < 2) {
        c->ticks++;
    }
}

KitRect kit_clip_enter(KitCanvas *canvas, KitRect area)
{
    KitRect saved = canvas->clip;
    int32_t x0 = area.x > saved.x ? area.x : saved.x;
    int32_t y0 = area.y > saved.y ? area.y : saved.y;
    int32_t x1 = area.x + area.w < saved.x + saved.w ? area.x + area.w : saved.x + saved.w;
    int32_t y1 = area.y + area.h < saved.y + saved.h ? area.y + area.h : saved.y + saved.h;

    canvas->clip = (KitRect){x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
    return saved;
}

/* An owner may change anything when told, so a notify that says nothing of what it changed
 * (kit_damage) leaves the window to redraw everything. */
void kit_notify_as(KitObject *object, uint32_t what, int32_t command)
{
    if (object && object->notify) {
        uint32_t claims = kit_scope_claims();
        object->notify(object, what, command, object->owner);
        kit_scope_told(claims);
    }
}
