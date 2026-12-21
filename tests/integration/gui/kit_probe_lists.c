/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <stdlib.h>
#include <string.h>

#include "../../../system/drawlist/drawlist.h"
#include "../../../system/include/software_font.h"
#include "kit.h"
#include "kit_probe.h"
#include "kit_window.h"

/* A window drawing with lists, whose lists a fake desktop (kit_window_drawer) runs with dl_run into an
 * image of its own, must hold after each step what a whole redraw in pixels would draw:
 *
 * - lists_restart: a step whose last list ended at 21 words, then a step of three scrolls, whose
 *   COPYs bring the next list to the same 21 words; its text must still set its style.
 * - lists_retry: a list the desktop fails with KERR_BUSY is sent, scroll and all, at the next step.
 * - lists_fifth_scroll: of five scrolls in a step, four go as COPYs and the fifth is redrawn.
 * - lists_resize: a resize drops the step's queued scroll, as the whole window is drawn again.
 * - lists_refused: a desktop that refuses the first list with KERR_INVALID gets no more lists, and
 *   the window draws its whole image in pixels. */

#define W 400
#define H 304
#define ROW 16
#define COLUMN 32 /* the rows' 4 glyphs */

/* Draws a row of 4 glyphs at the left of each 16 pixel row, the letter of row top + i. */
typedef struct {
    KitObject base;
    int32_t top;
} Rows;

static void rows_draw(KitObject *self, KitCanvas *canvas)
{
    Rows *r = (Rows *)self;
    char text[5] = {0, 0, 0, 0, 0};

    for (int32_t i = 0; i * ROW < self->area.h; i++) {
        memset(text, 'A' + (r->top + i) % 26, 4);
        kit_text(canvas, self->area.x, self->area.y + i * ROW, text, KIT_ROLE_INK, KIT_ROLE_FACE);
    }
}

static const KitClassTable rows_class = {KIT_OBJECT_V1, "ProbeRows", sizeof(Rows), 0, 0, 0, 0, rows_draw, 0, 0, 0};

/* The fake desktop: fails while fails is above 0, with answer, and otherwise runs the list. */
static uint8_t *target;
static int32_t fails, answer, calls, copies, last_count;

static int32_t fake_draw(GuiWindow *w, const uint32_t *words, int32_t count, bool continues)
{
    DlTarget t = {target, w->width, w->height, gui_pixels(w), software_font(), NULL};
    int32_t bounds[4];

    (void)continues;
    calls++;
    if (fails > 0) {
        fails--;
        return answer;
    }
    last_count = count;
    copies = 0;
    for (int32_t at = 0; at < count && (words[at] >> 16); at += (int32_t)(words[at] >> 16)) {
        copies += (words[at] & 0xFFFFu) == DL_COPY;
    }
    return dl_run(&t, words, count, bounds);
}

/* The image a whole redraw in pixels gives: the face, and the rows from r's top. */
static uint8_t *expected;

static bool drawn_as(KitWindow *kw, Rows *r, const uint8_t *image)
{
    KitCanvas c = {expected, W, H, {0, 0, W, H}, kit_window_theme(kw), NULL, NULL, false};
    kit_fill(&c, c.clip, KIT_ROLE_FACE);
    kit_draw(&r->base, &c);
    return memcmp(image, expected, (size_t)W * H) == 0;
}

static Rows *rooted(KitWindow *kw)
{
    Rows *r = (Rows *)kit_create("ProbeRows", 0, 0, 0);
    kit_window_root(kw, &r->base);
    return r;
}

/* The rows move up a row within the left column, as a view's text scrolls. */
static void scroll_up(KitWindow *kw, Rows *r)
{
    r->top++;
    kit_window_scroll(kw, (KitRect){0, 0, COLUMN, H}, -ROW);
}

/* One CLIP (5 words), the face's FILL (6), a STYLE (4) and a 4-glyph TEXT (6). */
static bool restart(KitWindow *kw, Rows *r)
{
    kit_window_step(kw);
    kit_window_damage(kw, (KitRect){0, 0, COLUMN, ROW});
    kit_window_step(kw);
    bool setup = last_count == 21;
    for (int32_t i = 0; i < 3; i++) {
        scroll_up(kw, r);
    }
    kit_window_step(kw);
    return setup && copies == 3 && drawn_as(kw, r, target);
}

static bool retry(KitWindow *kw, Rows *r)
{
    int32_t before = calls;
    fails = 1;
    answer = KERR_BUSY;
    scroll_up(kw, r);
    kit_window_step(kw);
    bool failed = calls == before + 1;
    kit_window_step(kw);
    return failed && copies == 1 && drawn_as(kw, r, target);
}

static bool fifth(KitWindow *kw, Rows *r)
{
    for (int32_t i = 0; i < 5; i++) {
        scroll_up(kw, r);
    }
    kit_window_step(kw);
    return copies == 4 && drawn_as(kw, r, target);
}

static int32_t same_size(GuiWindow *w, int32_t width, int32_t height)
{
    (void)w;
    return width == W && height == H ? 0 : KERR_INVALID;
}

static bool resized(KitWindow *kw, Rows *r)
{
    kit_window_resizer(kw, same_size);
    scroll_up(kw, r);
    kit_window_input(kw, 0x0B000000u | (uint32_t)H << 11 | W);
    kit_window_step(kw);
    kit_window_resizer(kw, 0);
    return copies == 0 && drawn_as(kw, r, target);
}

static bool refused(void)
{
    KitWindow *kw = kit_window_open("Kit refused", W, H, 320, 200);
    bool ok = kw != NULL;

    if (ok) {
        kit_window_drawer(kw, fake_draw);
        Rows *r = rooted(kw);
        calls = 0;
        fails = 1000;
        answer = KERR_INVALID;
        kit_window_step(kw);
        kit_window_damage(kw, (KitRect){0, 0, W, H});
        kit_window_step(kw);
        ok = calls == 1 && drawn_as(kw, r, gui_pixels(kit_window_gui(kw)));
    }
    fails = 0;
    kit_window_close(kw);
    return ok;
}

void check_lists(void)
{
    target = malloc((size_t)W * H);
    expected = malloc((size_t)W * H);
    KitWindow *kw = target && expected && kit_register(&rows_class) ? kit_window_open("Kit lists", W, H, 320, 200) : 0;
    Rows *r = kw ? rooted(kw) : 0;

    if (kw) {
        kit_window_drawer(kw, fake_draw);
        kit_window_draw_mode(kw, KIT_DRAW_LISTS);
    }
    report("lists_restart", r && restart(kw, r), "a list after COPYs skipped its clip or style");
    report("lists_retry", r && retry(kw, r), "a failed list's damage or scroll was not sent again");
    report("lists_fifth_scroll", r && fifth(kw, r), "five scrolls were not four COPYs and a redraw");
    report("lists_resize", r && resized(kw, r), "a resize kept a queued scroll");
    kit_window_close(kw);
    report("lists_refused", refused(), "a refused first list did not draw the window in pixels");
    free(target);
    free(expected);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
