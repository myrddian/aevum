/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

/* A window's damage as a few separate rectangles, so that a keystroke's row and the status line far
 * below it are drawn and presented without everything between them. */

static KitRect bound(KitRect a, KitRect b)
{
    int32_t x0 = a.x < b.x ? a.x : b.x;
    int32_t y0 = a.y < b.y ? a.y : b.y;
    int32_t x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    int32_t y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return (KitRect){x0, y0, x1 - x0, y1 - y0};
}

static int32_t area(KitRect r)
{
    return r.w * r.h;
}

/* Two rectangles are drawn as their bounds when that costs no more pixels than drawing both: when
 * one holds the other, or they meet along a whole side. A rectangle beside a tall one, such as a
 * view's new rows beside its scroll bar, stays apart, or the pair would cover the whole view. */
static bool joins(KitRect a, KitRect b)
{
    return area(bound(a, b)) <= area(a) + area(b);
}

static void take(KitDamage *d, int32_t i)
{
    d->count--;
    d->rect[i] = d->rect[d->count];
}

void kit_damage_add(KitDamage *d, KitRect r)
{
    int32_t i = 0;

    while (i < d->count) {
        if (joins(d->rect[i], r)) {
            r = bound(d->rect[i], r);
            take(d, i);
            i = 0;
        } else {
            i++;
        }
    }
    if (d->count == KIT_DAMAGE_MAX) {
        while (d->count > 0) {
            r = bound(d->rect[0], r);
            take(d, 0);
        }
    }
    d->rect[d->count++] = r;
}

static KitScope *scope;

void kit_scope_begin(KitScope *s, KitWindow *kw)
{
    s->window = kw;
    s->outer = scope;
    s->claims = 0;
    s->unclaimed = false;
    scope = s;
}

void kit_scope_end(KitScope *s)
{
    scope = s->outer;
}

uint32_t kit_scope_claims(void)
{
    return scope ? scope->claims : 0;
}

void kit_scope_unclaimed(void)
{
    if (scope) {
        scope->unclaimed = true;
    }
}

void kit_scope_told(uint32_t claims)
{
    if (scope) {
        scope->unclaimed = scope->unclaimed || scope->claims == claims;
        scope->claims = claims;
    }
}

void kit_scope_all(KitWindow *kw)
{
    if (scope && scope->window == kw) {
        scope->claims++;
        scope->unclaimed = false;
    }
}

void kit_damage(KitRect r)
{
    if (scope) {
        kit_window_damage(scope->window, r);
        scope->claims++;
    }
}

void kit_scroll(KitRect r, int32_t dy)
{
    if (scope) {
        kit_window_scroll(scope->window, r, dy);
        scope->claims++;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
