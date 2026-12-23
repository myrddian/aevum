/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_LIBKIT_WINDOW_STATE_H
#define AEVUM_LIBKIT_WINDOW_STATE_H

/* A window host's state, shared by window.c, which handles its events, and paint.c, which draws
 * and presents its image. */

/* In pixels the host draws into the writable page and presents with gui_present_rect alone, which
 * copies to the front without swapping pages, so the writable page always holds the whole current
 * image and a step need only draw what was damaged, and present what was damaged or scrolled. With
 * lists the desktop holds the image: a step sends the queued scrolls as COPYs and what was damaged
 * as commands, and the writable page holds only what PIXELS and KEYED commands read. */
#define KIT_SCROLLS 4

typedef struct {
    KitRect r;
    int32_t dy;
} KitScrollMove;

struct KitWindow {
    GuiWindow gui;
    struct KitTheme theme;
    KitObject *root;
    KitObject *overlay;
    KitObject *overlay_owner;
    KitObject *modal; /* takes every input event while it is set */
    KitObject *modal_owner;
    KitDamage damage; /* what the next step draws */
    KitDamage shown;  /* in pixels, what the next step presents without drawing: pixels a scroll moved */
    int32_t mode;     /* KIT_DRAW_UNKNOWN until the desktop answers the first list */
    KitScrollMove scroll[KIT_SCROLLS]; /* with lists, the scrolls the next step sends first */
    int32_t scrolls;
    int32_t px, py;   /* the pointer, from the last motion */
    uint32_t tick;    /* TimeMs at the last timer tick */
    int32_t want_w;   /* a resize still to make, or 0 */
    int32_t want_h;
    KitResizer resizer; /* gui_resize unless a test put another */
    KitDrawer drawer;   /* gui_draw unless a test put another */
    KitMenu *menu;      /* the menu tree last sent, or null */
    bool closing;       /* the root left a close request to the host */
};

/* Draws what was damaged and presents it with what was scrolled (paint.c). */
void kit_window_paint(KitWindow *kw);
/* kit_theme_load, which waits for room in the desktop's queue only when wait is set: a window's own
 * checks ask once and leave a full queue to the next tick, so its events never wait. */
int32_t kit_theme_ask(GuiWindow *w, struct KitTheme *out, bool wait);
/* Forgets the queued scrolls and damages the whole window, for a step that draws everything. */
void kit_window_redraw(KitWindow *kw);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
