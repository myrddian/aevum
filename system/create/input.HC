/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

static U0 Action(I32 i)
{
    painting = false;
    confirm = false;
    if (i < 4) {
        tab = i;
        replace_path = true;
        notice = "READY";
    } else if (i == 4) {
        run_pending = true;
        notice = "BUILDING   PLEASE WAIT";
    } else if (i == 5) {
        Save();
    }
}

static Bool OnMap()
{
    return mx >= 8 && mx < 488 && my >= 68 && my < 428;
}

// The compositor coalesces pointer motion. Connect successive map cells.
static U0 Dab()
{
    static I32 last_x, last_y;
    I32 x = (mx - 8) / 24;
    I32 y = (my - 68) / 24;
    I32 dx = x - last_x;
    I32 dy = y - last_y;
    I32 steps = dx < 0 ? -dx : dx;
    I32 height = dy < 0 ? -dy : dy;
    if (height > steps) {
        steps = height;
    }
    if (painting) {
        for (I32 i = 1; i < steps; i++) {
            world.map[last_y + dy * i / steps][last_x + dx * i / steps] = eraser ? 0 : brush;
        }
    }
    last_x = x;
    last_y = y;
    world.map[y][x] = eraser ? 0 : brush;
    changed = true;
    notice = "MAP EDITED";
}

static U0 Click(I32 button)
{
    confirm = false;
    if (mx < 8 || mx >= 488) {
        return;
    }
    if (my >= 6 && my < 34 && button == 1) {
        Action((mx - 8) / 80);
    } else if (tab == MAP && OnMap() && (button == 1 || button == 3)) {
        RememberMap();
        eraser = button == 3;
        painting = false;
        Dab();
        painting = true;
    } else if ((tab == MAP && my >= 442 && my < 488) ||
               (tab == ART && my >= 286 && my < 332)) {
        brush = (mx - 8) / 30;
    } else if (tab == CODE && my >= 64 && my < 544 && mx >= 48) {
        I32 start = FindLine(top + (my - 64) / 16);
        I32 end = End(start);
        caret = start + offset + (mx - 48) / 8;
        if (caret > end) {
            caret = end;
        }
        selected = false;
    } else if (tab == ART && my >= 82 && my < 194) {
        bank = (mx - 8) / 120;
    } else if (tab == ART && my >= 470 && my < 498) {
        Import((mx - 8) / 120);
    } else if (tab == ART && my >= LOAD_Y - 24 && my < LOAD_Y) {
        replace_path = true;
    }
}

static U0 Character(I32 ch)
{
    if (tab == CODE) {
        CodeChar(ch);
    } else if (tab == ART) {
        I32 n = strlen(file);
        if (ch == 8 || ch == 127) {
            if (n) {
                file[n - 1] = 0;
            }
            replace_path = false;
        } else if (ch >= ' ' && ch <= '~') {
            if (replace_path) {
                n = 0;
            }
            if (n < sizeof(file) - 1) {
                file[n++] = ch;
                file[n] = 0;
                replace_path = false;
            }
        }
    } else if (tab == MAP) {
        if (ch >= 'a' && ch <= 'z') {
            ch -= 32;
        }
        const U8 *digit = strchr(hex, ch);
        if (ch == 'Z') {
            UndoMap();
        } else if (ch > 0 && ch < 128 && digit) {
            brush = digit - hex;
        }
    }
}

static Bool Input(U32 e, Bool *dirty)
{
    I32 scan = e & 65535;
    U32 type = e >> 24;
    Bool down = (e & 65536) != 0;
    if (type == 2) {
        mx = e & 1023;
        my = (e >> 10) & 1023;
        if (painting && OnMap()) {
            Dab();
            *dirty = true;
        }
        return true;
    }
    if (type == 3) {
        if (down) {
            Click(e & 255);
            *dirty = true;
        } else {
            painting = false;
        }
    } else if (type == 1 && (scan == 224 || scan == 228)) {
        control = down;
    } else if (type == 1 && down) {
        if (scan == 41) {
            if (!Modified() || confirm) {
                return false;
            }
            confirm = true;
            notice = "F6 SAVE   ESC DISCARD";
        } else if (scan >= 58 && scan <= 63) {
            Action(scan - 58);
        } else if (control && scan == 22) {
            Action(5);
        } else if (control && tab == CODE) {
            CodeCtrl(scan - 4 + 'A');
        } else if (tab == CODE && scan >= 74 && scan <= 82) {
            CodeKey(scan);
        } else {
            return true;
        }
        *dirty = true;
    } else if (type == 7 && !control) {
        confirm = false;
        Character(e & 0x1fffff);
        *dirty = true;
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
