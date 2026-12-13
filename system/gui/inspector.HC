/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Modal glyph card. Its rows are opaque, so a live pixel surface can
// keep presenting underneath. On dismissal replay the current console grids.
#define INSPECT_X 21
#define INSPECT_Y 14
#define INSPECT_W 86
#define INSPECT_ACTIONS 13

static U0 InspectDamage()
{
    CoreRect card = {INSPECT_X * 8, INSPECT_Y * 16, INSPECT_W * 8, (INSPECT_ACTIONS + 1) * 16};
    Mark(&glyph_damage, card);
}

static U0 InspectLine(class Theme *t, I32 row, U8 *field, U8 *value)
{
    RowClear(t->icon, t->icon_back);
    if (*field) {
        RowText(2, "              ", t->bar_text, t->bar, false);
        RowText(3, field, t->bar_text, t->bar, false);
    }
    RowText(18, value, t->icon, t->icon_back, false);
    ScreenCells(INSPECT_X, INSPECT_Y + row, chrome_row, INSPECT_W);
}

static U0 InspectDraw(class Theme *t)
{
    class DeskObject *o = &objects[inspected];
    class DeskObject *p = o->error ? o : &objects[o->resolved];
    U8 *target = o->error ? (U8 *)"" : p->target;
    RowClear(t->icon_back, t->icon);
    RowText(2, "CONS-32   /   OBJECT INSPECTOR", t->icon_back, t->icon, false);
    RowText(72, "Esc  [Close]", t->icon_back, t->icon, false);
    ScreenCells(INSPECT_X, INSPECT_Y, chrome_row, INSPECT_W);
    InspectLine(t, 1, "", "");
    InspectLine(t, 2, ":name", o->label);
    InspectLine(t, 3, ":class", o->kind);
    InspectLine(t, 4, ":id", o->id);
    U8 *dir = ObjectDirectory(o->parent);
    InspectLine(t, 5, ":directory", strlen(dir) > 68 ? dir + strlen(dir) - 68 : dir);
    InspectLine(t, 6, ":entry", o->file);
    if (!o->error && !strcmp(o->kind, "shadow")) {
        InspectLine(t, 7, ":location", ObjectDirectory(p->parent));
    } else {
        InspectLine(t, 7, "", "");
    }
    InspectLine(t, 8, ":reference", !strcmp(o->kind, "shadow") ? o->target : (U8 *)"-");
    InspectLine(t, 9, o->error ? ":error" : ":resolves-to", o->error ? o->error : p->id);
    InspectLine(t, 10, ":target", target);
    InspectLine(t, 11, "", strlen(target) > 68 ? target + 68 : (U8 *)"");
    InspectLine(t, 12, "", "");
    RowClear(t->icon_back, t->icon);
    if (!o->error) {
        RowText(3, "[Open]", t->bar_text, t->bar, false);
        RowText(13, "[Make shadow]", t->bar_text, t->bar, false);
    }
    RowText(30, "[Lisp Listener]", t->bar_text, t->bar, false);
    if (!o->error && o->parent >= 0) {
        RowText(49, "[Pin to desktop]", t->bar_text, t->bar, false);
    } else {
        RowText(49, "*object*  =  (id class path)", t->icon_back, t->icon, false);
    }
    ScreenCells(INSPECT_X, INSPECT_Y + INSPECT_ACTIONS, chrome_row, INSPECT_W);
}

static U0 InspectAction(class GuiState *g, U32 key)
{
    I32 slot = inspected;
    inspected = -1;
    InspectDamage();
    if (key == 'l') {
        ObjectListen(g, slot);
    } else if (!objects[slot].error && key == 's') {
        ObjectShadow(g, slot, object_parent);
    } else if (!objects[slot].error && key == 'p' && object_parent >= 0) {
        ObjectShadow(g, slot, -1);
    } else if (!objects[slot].error && key == 'o') {
        ObjectOpen(g, slot);
    }
}

static Bool InspectEvent(class GuiState *g, U32 event)
{
    if (inspected < 0) {
        return false;
    }
    U32 type = event >> 24;
    if (type == ROUTE_MOTION) {
        g->pointer_x = event & 1023;
        g->pointer_y = (event >> 10) & 1023;
    } else if (type == ROUTE_BUTTON && (event & 255) == ROUTE_LEFT && !(event & ROUTE_PRESSED)) {
        swallow = false;
    } else if (type == ROUTE_BUTTON && (event & 255) == ROUTE_LEFT) {
        I32 x = g->pointer_x / 8 - INSPECT_X;
        I32 y = g->pointer_y / 16 - INSPECT_Y;
        if (y == 0 && x >= 72 && x < 84) {
            InspectAction(g, 0);
        } else if (y == INSPECT_ACTIONS && x >= 30 && x < 45) {
            InspectAction(g, 'l');
        } else if (y == INSPECT_ACTIONS && !objects[inspected].error) {
            if (x >= 3 && x < 9) {
                InspectAction(g, 'o');
            } else if (x >= 13 && x < 26) {
                InspectAction(g, 's');
            } else if (x >= 49 && x < 65 && object_parent >= 0) {
                InspectAction(g, 'p');
            }
        }
        swallow = inspected < 0;
    } else if (type == ROUTE_KEY && (event & ROUTE_PRESSED) && (event & 65535) == 41) {
        InspectAction(g, 0);
    } else if (type == ROUTE_CHAR) {
        U32 c = event & 0x1FFFFF;
        if ((c == 'p' && object_parent >= 0) || c == 's' || c == 'o' || c == 'l' ||
            c == 27 || c == '\n' || c == '\r') {
            InspectAction(g, c == '\n' || c == '\r' ? 'o' : c);
        }
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
