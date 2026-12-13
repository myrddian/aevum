/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"
#include "words.h"

Sheet *sheet;
Motion motion;
int mouse_x, mouse_y, speed = 1;
bool button, dirty, changed;

void reset_sheet(void)
{
    Turtle initial = {0, 0, 0, 0, 7, 1, WRAPPING, 1, true};
    sheet->t = initial;
    memset(sheet->ink, 7, AREA);
    memset(sheet->marks, 0, AREA / 8);
    motion.kind = 0;
    dirty = true;
}

static bool outside(int x, int y)
{
    return x < -240000 || x > 239000 || y < -159000 || y > 160000;
}

static void position(int x, int y)
{
    Turtle *t = &sheet->t;
    if (t->edge == WRAPPING) {
        x = wrap(x % 480000 + 240000, 480000) - 240000;
        y = 160000 - wrap(160000 - y % 320000, 320000);
    }
    t->x = x;
    t->y = y;
}

void mark(int x, int y)
{
    Turtle *t = &sheet->t;
    if (x < 0 || x >= WIDTH || y < 0 || y >= PAPER) {
        return;
    }
    int index = y * WIDTH + x;
    uint8_t bit = 1u << (index & 7);
    if (t->pen == 2) {
        sheet->ink[index] = t->paper;
        sheet->marks[index / 8] &= ~bit;
    } else {
        sheet->ink[index] = t->ink;
        sheet->marks[index / 8] |= bit;
    }
    changed = true;
}

static void stamp(int x, int y)
{
    Turtle *t = &sheet->t;
    if (!t->pen) {
        return;
    }
    if (t->edge == WRAPPING) {
        x = wrap(x, WIDTH);
        y = wrap(y, PAPER);
    }
    int n = t->size;
    if (n == 1) {
        mark(x, y);
        return;
    }
    int offset = 1 - n % 2;
    for (int j = -(n - 1) / 2; j <= n / 2; j++) {
        for (int i = -(n - 1) / 2; i <= n / 2; i++) {
            int dx = 2 * i - offset, dy = 2 * j - offset;
            if (dx * dx + dy * dy <= n * n) {
                mark(x + i, y + j);
            }
        }
    }
}

static void turn(int angle)
{
    motion.kind = angle ? TURN : 0;
    motion.turn = angle;
}

static void travel(int x, int y, bool home)
{
    if (vm.error[0]) {
        return;
    }
    Turtle *t = &sheet->t;
    if (t->edge == FENCED && outside(x, y)) {
        fail("That would cross the fence.");
        return;
    }
    Motion *m = &motion;
    m->kind = home ? GO_HOME : WALK;
    m->target_x = x;
    m->target_y = y;
    m->x = 240 + pixel(t->x);
    m->y = 160 - pixel(t->y);
    int dx = 240 + pixel(x) - m->x;
    int dy = 160 - pixel(y) - m->y;
    m->dx = dx < 0 ? -dx : dx;
    m->dy = dy < 0 ? -dy : dy;
    m->sx = dx < 0 ? -1 : 1;
    m->sy = dy < 0 ? -1 : 1;
    m->error = m->dx - m->dy;
    m->left = m->dx > m->dy ? m->dx : m->dy;
    stamp(m->x, m->y);
}

static void walk(int budget)
{
    Motion *m = &motion;
    while (m->left && budget--) {
        int twice = m->error * 2;
        if (twice >= -m->dy) {
            m->error -= m->dy;
            m->x += m->sx;
        }
        if (twice <= m->dx) {
            m->error += m->dx;
            m->y += m->sy;
        }
        stamp(m->x, m->y);
        m->left--;
    }
    if (m->left) {
        int x = m->x - 240, y = 160 - m->y;
        if (x <= 2147483 && x >= -2147483 && y <= 2147483 && y >= -2147483) {
            position(x * UNIT, y * UNIT);
        }
    } else {
        position(m->target_x, m->target_y);
        if (m->kind == GO_HOME) {
            sheet->t.angle = 0;
        }
        m->kind = 0;
    }
}

void move_step(int budget)
{
    if (motion.kind == TURN) {
        int a = motion.turn;
        int limit = speed == 2 ? LIMIT : budget * 1500;
        int delta = a > limit ? limit : a < -limit ? -limit : a;
        sheet->t.angle = wrap(sheet->t.angle + delta % 360000, 360000);
        turn(a - delta);
    } else if (motion.kind) {
        walk(budget);
    }
    dirty = true;
    if (!motion.kind && vm.step) {
        vm.paused = true;
    }
}

static void move(int op, Value a, Value b)
{
    Turtle *t = &sheet->t;
    if (op == L_HOME) {
        travel(0, 0, true);
        return;
    }
    if (op == L_SETPOS) {
        if (!list(a) || length_of(a) != 2) {
            fail("Try SETPOS [10 20].");
            return;
        }
        b = first(rest(a));
        a = first(a);
    }
    int n = number(a);
    if (vm.error[0]) {
        return;
    }
    if (op == L_RIGHT || op == L_LEFT) {
        turn(op == L_LEFT ? -n : n);
        return;
    }
    if (op == L_SETHEADING) {
        turn(wrap(wrap(n, 360000) - t->angle + 180000, 360000) - 180000);
        return;
    }
    int x = n, y = t->y;
    if (op == L_FORWARD || op == L_BACK) {
        if (op == L_BACK) {
            n = -n;
        }
        x = plus(t->x, times_ratio(n, sine(t->angle), 1000000));
        y = plus(t->y, times_ratio(n, sine(90000 - t->angle), 1000000));
    } else if (op == L_SETY) {
        x = t->x;
        y = n;
    } else if (op != L_SETX) {
        y = number(b);
    }
    travel(x, y, false);
}

static void style(int op, Value a)
{
    Turtle *t = &sheet->t;
    int n = integer(a);
    if (vm.error[0]) {
        return;
    }
    if (op == L_SETPENSIZE) {
        if (n < 1 || n > 16) {
            fail("Pen sizes are 1 to 16.");
            return;
        }
        t->size = n;
    } else if (n < 0 || n > 15) {
        fail("Choose a colour from 0 to 15.");
    } else if (op == L_SETPENCOLOR) {
        t->ink = n;
    } else {
        t->paper = n;
        for (int i = 0; i < AREA; i += 8) {
            int mask = sheet->marks[i / 8];
            if (!mask) {
                memset(sheet->ink + i, n, 8);
            } else {
                for (int j = 0; j < 8; j++) {
                    if (!(mask & (1 << j))) {
                        sheet->ink[i + j] = n;
                    }
                }
            }
        }
        changed = true;
    }
}

static void surface(Frame *f)
{
    Turtle *t = &sheet->t;
    int op = f->op;
    switch (op) {
    case L_CLEAN:
    case L_CLEARSCREEN:
        if (op == L_CLEARSCREEN) {
            t->x = 0;
            t->y = 0;
            t->angle = 0;
        }
        memset(sheet->ink, t->paper, AREA);
        memset(sheet->marks, 0, AREA / 8);
        changed = true;
        break;
    case L_WRAP:
        t->edge = WRAPPING;
        position(t->x, t->y);
        break;
    case L_FENCE:
        if (outside(t->x, t->y)) {
            fail("Move inside the paper first.");
        } else {
            t->edge = FENCED;
        }
        break;
    case L_WINDOW:
        t->edge = UNBOUNDED;
        break;
    case L_LABEL:
        label(display(f->arg[0], false));
        break;
    }
}

void draw_command(Frame *f)
{
    int op = f->op;
    Turtle *t = &sheet->t;
    Value v = 0;
    if (op <= L_HOME) {
        move(op, f->arg[0], f->arg[1]);
    } else if (op >= L_CLEAN) {
        surface(f);
    } else {
        switch (op) {
        case L_POS:
            v = pair(numeric(t->x), pair(numeric(t->y), NIL));
            break;
        case L_XCOR:
            v = numeric(t->x);
            break;
        case L_YCOR:
            v = numeric(t->y);
            break;
        case L_HEADING:
            v = numeric(t->angle);
            break;
        case L_PENUP:
        case L_PENDOWN:
        case L_PENERASE:
            t->pen = op == L_PENUP ? 0 : op == L_PENDOWN ? 1 : 2;
            break;
        case L_PENDOWNPRED:
            v = logical(t->pen != 0);
            break;
        case L_SETPENSIZE:
        case L_SETPENCOLOR:
        case L_SETBACKGROUND:
            style(op, f->arg[0]);
            break;
        case L_PENCOLOR:
            v = numeric(t->ink * UNIT);
            break;
        case L_PENSIZE:
            v = numeric(t->size * UNIT);
            break;
        case L_BACKGROUND:
            v = numeric(t->paper * UNIT);
            break;
        case L_SHOWTURTLE:
        case L_HIDETURTLE:
            t->visible = op == L_SHOWTURTLE;
            break;
        case L_SHOWNPRED:
            v = logical(t->visible);
            break;
        }
    }
    if (!v) {
        dirty = true;
    }
    finish(v);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
