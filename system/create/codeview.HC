/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The code document, a CodeView: the source in theme roles beside its line numbers, a vertical
// ScrollBar that the view owns, a caret that a click places and CREATE v1's editor keys. A project
// has one code document, so the view keeps its place in the studio's own state, which outlives a
// rebuilt layout: caret, top (the first line shown) and offset (the first column shown).
#define CODE_GUTTER 48
#define CODE_BAR 16
#define CODE_ROW 16
#define CODE_WHEEL 3

class CodeView {
    KitObject base;
    KitObject *bar;
};

static Bool code_follow;     // the caret moved, so the next draw scrolls it into view
static KitObject *code_view; // the CodeView that is open, or null

// The offset of line, from 0, or the end of the source past its last line.
static I32 FindLine(I32 line)
{
    I32 at = 0;
    while (line-- > 0 && at < length) {
        at = End(at);
        if (at < length) {
            at++;
        }
    }
    return at;
}

// The line, from 0, that holds offset at.
static I32 LineOf(I32 at)
{
    I32 line = 0;
    for (I32 i = 0; i < at; i++) {
        line += source[i] == '\n';
    }
    return line;
}

static I32 CodeRows(KitObject *self)
{
    I32 rows = self->area.h / CODE_ROW;
    return rows > 0 ? rows : 1;
}

static I32 CodeCols(KitObject *self)
{
    I32 cols = (self->area.w - CODE_GUTTER - CODE_BAR) / 8;
    if (cols > CODE_COLS_MAX) {
        return CODE_COLS_MAX;
    }
    return cols > 0 ? cols : 1;
}

// Moves the caret to the start of line, from 1, and scrolls it into view.
U0 CodeGoto(I32 line)
{
    caret = FindLine(line > 0 ? line - 1 : 0);
    selected = false;
    code_follow = true;
}

static I32 Decimal(I32 n, U8 *out)
{
    U8 digits[12];
    I32 count = 0;
    do {
        digits[count++] = '0' + n % 10;
        n /= 10;
    } while (n);
    for (I32 i = 0; i < count; i++) {
        out[i] = digits[count - 1 - i];
    }
    out[count] = 0;
    return count;
}

// The status line's report of the caret on line: Ln L, Col C, both from 1.
static U0 CodeWhere(I32 line, U8 *out)
{
    strcpy(out, "Ln ");
    I32 n = 3 + Decimal(line, out + 3);
    strcpy(out + n, ", Col ");
    Decimal(caret - Start(caret) + 1, out + n + 6);
}

// Shows the caret if it moved, keeps top within the lines and brings the bar in line.
static U0 CodeFit(class CodeView *v)
{
    KitValue value;
    I32 rows = CodeRows(&v->base);
    I32 cols = CodeCols(&v->base);
    I32 lines = LineOf(length) + 1;
    if (code_follow) {
        I32 line = LineOf(caret);
        I32 col = caret - Start(caret);
        if (line < top || line >= top + rows) {
            top = line < top ? line : line - rows + 1;
        }
        if (col < offset || col >= offset + cols) {
            offset = col < cols ? 0 : col - cols + 1;
        }
        code_follow = false;
    }
    if (top > lines - rows) {
        top = lines - rows;
    }
    if (top < 0) {
        top = 0;
    }
    value.type = KIT_VALUE_INT;
    value.number = lines << 16 | rows;
    kit_set(v->bar, KIT_PROP_RANGE, &value);
    value.number = top;
    kit_set(v->bar, KIT_PROP_VALUE, &value);
}

// Shows the code view's text scrolled from line was to top by moving the pixels already drawn, so
// that only the rows that come into view are drawn, and the scroll bar, which shows top.
static U0 CodeScrolled(I32 was)
{
    KitRect text = code_view->area;
    text.w -= CODE_BAR;
    if (top != was) {
        kit_scroll(text, (was - top) * CODE_ROW);
    }
    kit_damage(((class CodeView *)code_view)->bar->area);
}

static U0 CodeBarChanged(KitObject *bar, U32 what, I32 command, U0 *owner)
{
    KitValue value;
    I32 was = top;
    if (what == KIT_CHANGED && !kit_get(bar, KIT_PROP_VALUE, &value)) {
        top = value.number;
    }
    if (code_view) {
        CodeScrolled(was);
    }
}

static U0 CodeInit(KitObject *self)
{
    code_view = self;
    ((class CodeView *)self)->bar = kit_create("ScrollBar", &CodeBarChanged, NULL, 0);
}

// A rebuilt layout makes the new view before it destroys the old one.
static U0 CodeDestroy(KitObject *self)
{
    if (code_view == self) {
        code_view = NULL;
    }
    kit_destroy(((class CodeView *)self)->bar);
}

static U0 CodeMeasure(KitObject *self, KitSize *wanted)
{
    wanted->w = CODE_GUTTER + 16 * 8 + CODE_BAR;
    wanted->h = 4 * CODE_ROW;
}

static U0 CodePlace(KitObject *self, KitRect area)
{
    KitRect bar;
    bar.x = area.x + area.w - CODE_BAR;
    bar.y = area.y;
    bar.w = CODE_BAR;
    bar.h = area.h;
    kit_place(((class CodeView *)self)->bar, bar);
    CodeFit((class CodeView *)self);
}

// One line: its number in the gutter, then its text. Select All shows every line selected, and the
// last build's first error fills its line.
static U0 CodeRow(KitCanvas *canvas, KitObject *self, I32 line, I32 at, I32 y)
{
    U8 number[12];
    KitRect a = self->area;
    KitRect fill;
    U8 bg = KIT_ROLE_PANE;
    I32 fg = -1;
    I32 n = Decimal(line + 1, number);
    if (selected) {
        bg = KIT_ROLE_SELECT;
        fg = KIT_ROLE_SELECT_INK;
    } else if (line + 1 == error_line) {
        bg = KIT_ROLE_ERROR;
        fg = KIT_ROLE_LIGHT;
    }
    kit_text(canvas, a.x + 8 * (5 - n), y, number, INK_COMMENT, KIT_ROLE_PANE);
    fill.x = a.x + CODE_GUTTER;
    fill.y = y;
    fill.w = a.w - CODE_GUTTER - CODE_BAR;
    fill.h = CODE_ROW;
    if (bg != KIT_ROLE_PANE) {
        kit_fill(canvas, fill, bg);
    }
    SourceLine(canvas, at, End(at), fill.x, y, CodeCols(self), bg, fg);
}

static U0 CodeCaret(KitCanvas *canvas, KitObject *self)
{
    KitRect bar;
    I32 line = LineOf(caret);
    I32 col = caret - Start(caret) - offset;
    if (selected || line < top || line > top + CodeRows(self) || col < 0 || col >= CodeCols(self)) {
        return;
    }
    bar.x = self->area.x + CODE_GUTTER + 8 * col;
    bar.y = self->area.y + CODE_ROW * (line - top);
    bar.w = 2;
    bar.h = CODE_ROW;
    kit_fill(canvas, bar, line + 1 == error_line ? KIT_ROLE_LIGHT : KIT_ROLE_ACCENT);
}

// Also the row that the view's foot cuts through. Rows outside the clip are skipped.
static U0 CodeDraw(KitObject *self, KitCanvas *canvas)
{
    class CodeView *v = (class CodeView *)self;
    CodeFit(v);
    Highlight();
    kit_fill(canvas, self->area, KIT_ROLE_PANE);
    I32 at = FindLine(top);
    for (I32 r = 0; r <= CodeRows(self) && at <= length; r++) {
        I32 y = self->area.y + CODE_ROW * r;
        if (y + CODE_ROW > canvas->clip.y && y < canvas->clip.y + canvas->clip.h) {
            CodeRow(canvas, self, top + r, at, y);
        }
        at = End(at) + 1;
    }
    CodeCaret(canvas, self);
    kit_draw(v->bar, canvas);
}

// A press puts the caret at the nearest character boundary of the line under the pointer.
static U0 CodeClick(KitObject *self, I32 x, I32 y)
{
    I32 line = top + (y - self->area.y) / CODE_ROW;
    I32 last = LineOf(length);
    I32 dx = x - self->area.x - CODE_GUTTER + 4;
    I32 at = FindLine(line < last ? line : last);
    I32 col = offset + (dx > 0 ? dx / 8 : 0);
    caret = at + col < End(at) ? at + col : End(at);
    selected = false;
    code_follow = true;
}

#include "codekeys.HC"

static Bool code_typed; // the code view took the key or character being handled

static Bool CodeEvent(KitObject *self, const KitEvent *e)
{
    class CodeView *v = (class CodeView *)self;
    KitRect a = self->area;
    if (e->kind == KIT_EV_WHEEL && Inside(a, e->x, e->y)) {
        I32 was = top;
        I32 shift = offset;
        top -= (I32)e->code * CODE_WHEEL;
        CodeFit(v);
        if (offset != shift) {
            kit_damage(a); // a caret still to follow moved the columns too
        } else {
            CodeScrolled(was);
        }
        return true;
    }
    if (e->kind == KIT_EV_BUTTON && e->pressed && Inside(a, e->x, e->y)) {
        if (e->x >= a.x + a.w - CODE_BAR) {
            return kit_event(v->bar, e);
        }
        I32 slot = ViewFind(VIEW_CODE, 0);
        if (slot >= 0) {
            ViewChosen(slot);
        }
        CodeClick(self, e->x, e->y);
        kit_damage(a);
        return true;
    }
    if (e->kind == KIT_EV_BUTTON || e->kind == KIT_EV_MOTION) {
        return kit_event(v->bar, e);
    }
    Bool used = e->kind == KIT_EV_KEY && e->pressed && CodeKey(CodeRows(self), e->code);
    used = used || (e->kind == KIT_EV_CHAR && CodeChar(e->code));
    if (used) {
        code_typed = true;
        Unchanged(); // Typed marks what the key changed once the view has followed the caret
    }
    return used;
}

// KIT_PROP_VALUE is the caret's line, from 1. Setting it is CodeGoto.
static I32 CodeGet(KitObject *self, U32 property, KitValue *out)
{
    if (property != KIT_PROP_VALUE) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_INT;
    out->number = LineOf(caret) + 1;
    return 0;
}

static I32 CodeSet(KitObject *self, U32 property, const KitValue *value)
{
    if (property != KIT_PROP_VALUE) {
        return KIT_NO_PROPERTY;
    }
    CodeGoto(value->number);
    return 0;
}

static const KitClassTable code_class = {KIT_OBJECT_V1, "CodeView", sizeof(class CodeView), &CodeInit,
                                         &CodeDestroy, &CodeMeasure, &CodePlace, &CodeDraw, &CodeEvent,
                                         &CodeGet, &CodeSet};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
