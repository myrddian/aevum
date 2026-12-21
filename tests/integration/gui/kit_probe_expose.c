/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"
#include "kit_window.h"

/* A window drawing with lists on the V2 desktop that sleeps through a burst of input while the
 * desktop loses its image, for tests/gui/expose_backlog.py. It fills itself with one role, then
 * redraws in another, which the desktop draws on the GPU only, so its own copy keeps the first.
 * After EXPOSE READY it sleeps, takes no events, while the test sends more characters than the
 * port and the backlog hold and lends the display to a full-screen program, which overwrites the
 * image. Then it runs its event loop, changes one corner, which is its next ordinary list, and
 * prints EXPOSE DONE. The test reads the window: only an expose that reached it, late, redraws
 * the rest. */

#define W 400
#define H 304
#define CORNER 16

typedef struct {
    KitObject base;
    uint32_t corner;
} Plain;

static void plain_draw(KitObject *self, KitCanvas *canvas)
{
    Plain *p = (Plain *)self;
    KitRect corner = {self->area.x, self->area.y, CORNER, CORNER};

    kit_fill(canvas, self->area, (uint8_t)self->flags);
    kit_fill(canvas, corner, (uint8_t)p->corner);
    kit_text(canvas, self->area.x + 40, self->area.y + 40, "EXPOSE", KIT_ROLE_INK, (uint8_t)self->flags);
}

static const KitClassTable plain_class = {KIT_OBJECT_V1, "ProbePlain", sizeof(Plain), 0, 0, 0, 0, plain_draw, 0, 0, 0};

static void run_for(KitWindow *kw, uint32_t ms)
{
    uint32_t start = TimeMs();
    while (TimeMs() - start < ms) {
        kit_window_step(kw);
        TaskSleep(10);
    }
}

int check_expose(void)
{
    KitWindow *kw = kit_register(&plain_class) ? kit_window_open("Expose", W, H, 320, 200) : 0;
    Plain *p = kw ? (Plain *)kit_create("ProbePlain", 0, 0, 0) : 0;
    KitRect all = {0, 0, W, H};
    KitRect corner = {0, 0, CORNER, CORNER};

    if (!p) {
        Print("EXPOSE FAILED\n");
        return 1;
    }
    p->base.flags = KIT_ROLE_GO;
    p->corner = KIT_ROLE_GO;
    kit_window_root(kw, &p->base);
    run_for(kw, 500);
    p->base.flags = KIT_ROLE_ACCENT;
    p->corner = KIT_ROLE_ACCENT;
    kit_window_damage(kw, all);
    run_for(kw, 500);
    Print("EXPOSE READY\n");
    TaskSleep(20000);
    run_for(kw, 200);
    p->corner = KIT_ROLE_INK;
    kit_window_damage(kw, corner);
    run_for(kw, 1500);
    Print("EXPOSE DONE\n");
    run_for(kw, 60000);
    kit_window_close(kw);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
