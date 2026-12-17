/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <stdlib.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Scrolling by moving pixels (kit_scroll). The root is a Ruled view: 16-pixel lines of a few roles,
 * each with a tick placed by its number, beside a gutter that does not scroll. A wheel notch moves
 * three lines with kit_scroll; key 1 marks a line near the foot without drawing it, and key 2 jumps
 * further than the view is high. After each event the step's image must equal a full redraw, and a
 * plain notch must draw only the three lines that come into view. Damage marked before a scroll
 * must follow its pixels, and an overlay over the view must make the scroll a redraw. */

#define W 400
#define H 304
#define LINE 16
#define GUTTER 16
#define KEY_MARK 1
#define KEY_JUMP 2

typedef struct {
    KitObject base;
    int32_t top;
    int32_t mark;
    int32_t painted; /* rows of the lines drawn, summed over the draws */
} Ruled;

static const uint8_t bands[5] = {KIT_ROLE_PANE, KIT_ROLE_GO, KIT_ROLE_SELECT, KIT_ROLE_STOP, KIT_ROLE_ACCENT};

static KitRect lines_of(KitObject *self)
{
    KitRect r = self->area;
    r.w -= GUTTER;
    return r;
}

static int32_t rows_met(KitRect a, KitRect b)
{
    int32_t y0 = a.y > b.y ? a.y : b.y;
    int32_t y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    bool across = a.x < b.x + b.w && b.x < a.x + a.w;
    return across && y1 > y0 ? y1 - y0 : 0;
}

static void ruled_draw(KitObject *self, KitCanvas *canvas)
{
    Ruled *r = (Ruled *)self;
    KitRect a = self->area;

    r->painted += rows_met(canvas->clip, lines_of(self));
    kit_fill(canvas, (KitRect){a.x + a.w - GUTTER, a.y, GUTTER, a.h}, KIT_ROLE_DARK);
    for (int32_t i = 0; i * LINE < a.h; i++) {
        int32_t line = r->top + i;
        int32_t y = a.y + i * LINE;
        uint8_t role = line == r->mark ? KIT_ROLE_ERROR : bands[line % 5];
        kit_fill(canvas, (KitRect){a.x, y, a.w - GUTTER, LINE}, role);
        kit_fill(canvas, (KitRect){a.x + line * 13 % 300, y, 8, 4}, KIT_ROLE_LIGHT);
    }
}

static void ruled_move(Ruled *r, int32_t lines)
{
    int32_t was = r->top;
    r->top = r->top + lines < 0 ? 0 : r->top + lines;
    kit_scroll(lines_of(&r->base), (was - r->top) * LINE);
}

static bool ruled_event(KitObject *self, const KitEvent *e)
{
    Ruled *r = (Ruled *)self;

    if (e->kind == KIT_EV_WHEEL) {
        ruled_move(r, -(int32_t)e->code * 3);
        return true;
    }
    if (e->kind != KIT_EV_KEY || !e->pressed) {
        return false;
    }
    if (e->code == KEY_MARK) {
        r->mark = r->top + 17;
        kit_damage((KitRect){self->area.x, self->area.y + 17 * LINE, W - GUTTER, LINE});
        return true;
    }
    ruled_move(r, 30);
    return true;
}

static const KitClassTable ruled_class = {KIT_OBJECT_V1, "Ruled", sizeof(Ruled), 0, 0, 0, 0,
                                          ruled_draw,    ruled_event, 0,  0};

typedef struct {
    KitWindow *kw;
    Ruled *view;
    uint8_t *kept;
    bool exact;
} Scroll;

static uint32_t key(uint32_t code, bool pressed)
{
    return 0x01000000u | (pressed ? 0x10000u : 0) | code;
}

/* Feeds the words and steps, then redraws everything and compares. Returns the rows of lines the
 * first step drew. */
static int32_t feed(Scroll *s, const uint32_t *words, int32_t count)
{
    GuiWindow *g = kit_window_gui(s->kw);

    s->view->painted = 0;
    for (int32_t i = 0; i < count; i++) {
        kit_window_input(s->kw, words[i]);
    }
    kit_window_step(s->kw);
    int32_t painted = s->view->painted;
    memcpy(s->kept, gui_pixels(g), (size_t)W * H);
    kit_window_damage(s->kw, (KitRect){0, 0, W, H});
    kit_window_step(s->kw);
    s->exact = s->exact && memcmp(s->kept, gui_pixels(g), (size_t)W * H) == 0;
    return painted;
}

static bool script(Scroll *s, KitObject *patch)
{
    const uint32_t down[] = {0x02000000u | 100u << 10 | 100u, 0x03010000u | 7u, 0x03000000u | 7u};
    const uint32_t up[] = {0x03010000u | 6u, 0x03000000u | 6u};
    const uint32_t marked[] = {key(KEY_MARK, true), key(KEY_MARK, false), 0x03010000u | 7u};
    const uint32_t jump[] = {key(KEY_JUMP, true), key(KEY_JUMP, false)};

    bool band = feed(s, down, 3) == 3 * LINE;
    band = band && feed(s, up, 2) == 3 * LINE;
    band = band && feed(s, down, 3) == 3 * LINE;
    feed(s, marked, 3);
    feed(s, jump, 2);
    kit_place(patch, (KitRect){40, 100, 80, 20});
    kit_window_overlay(s->kw, patch, patch);
    bool redrawn = feed(s, down, 3) == H;
    kit_window_overlay(s->kw, patch, NULL);
    return band && redrawn;
}

void check_scroll(void)
{
    Scroll s = {0, 0, malloc((size_t)W * H), true};

    if (!s.kept || !kit_register(&ruled_class)) {
        report("scroll_exact", false, "ruled class or buffer");
        return;
    }
    s.kw = kit_window_open("Kit scroll", W, H, 320, 200);
    if (!s.kw) {
        report("scroll_exact", false, "kit_window_open");
        return;
    }
    /* The checks read the writable page, which holds the image only in pixels. */
    kit_window_draw_mode(s.kw, KIT_DRAW_PIXELS);
    s.view = (Ruled *)kit_create("Ruled", 0, 0, 0);
    s.view->mark = -1;
    kit_window_root(s.kw, &s.view->base);
    kit_window_step(s.kw);
    KitObject *patch = kit_create("Label", 0, 0, 0);
    bool drawn = script(&s, patch);
    report("scroll_exact", s.exact, "a scrolled image differed from a full redraw");
    report("scroll_band", drawn, "a scroll drew more than the rows it uncovered, or an overlay's did not redraw");
    kit_destroy(patch);
    kit_window_close(s.kw);
    free(s.kept);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
