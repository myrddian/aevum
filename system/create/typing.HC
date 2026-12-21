/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Keystrokes in the code view redraw only what they change. Drawing the whole window takes about
// as long as a typist waits between keys, so a keystroke that leaves the line count, the columns,
// the selection, the error line and the colours of the following lines alone redraws the rows from
// the caret's old line to its new one and the status line; when it also scrolled, as the caret
// left the view, the rows already drawn move first (kit_scroll). Any other keystroke redraws the
// code view and the status line, as does one the code view took without a change the state shows;
// changes of layout still redraw the whole window. Another object that takes the key marks its own.
class CodeState {
    I32 caret, line, length, lines, top, offset, error_line;
    Bool selected;
    U32 tail; // a hash of the syntax roles after the caret's line
};

static U32 InkTail(I32 from)
{
    U32 hash = 0;
    Highlight();
    for (I32 i = from; i < length; i++) {
        hash = hash * 31 + ink[i];
    }
    return hash;
}

static U0 CodeStateOf(class CodeState *s)
{
    s->caret = caret;
    s->line = LineOf(caret);
    s->length = length;
    s->lines = LineOf(length);
    s->top = top;
    s->offset = offset;
    s->error_line = error_line;
    s->selected = selected;
    s->tail = InkTail(End(caret));
}

static Bool CodeSame(class CodeState *a, class CodeState *b)
{
    return a->caret == b->caret && a->length == b->length && a->top == b->top && a->offset == b->offset &&
           a->error_line == b->error_line && a->selected == b->selected && a->tail == b->tail;
}

// The rows from line a to line b, within the view, from the gutter to the scroll bar.
static KitRect CodeLines(I32 a, I32 b)
{
    KitRect r = code_view->area;
    I32 rows = CodeRows(code_view);
    I32 first = (a < b ? a : b) - top;
    I32 last = (a < b ? b : a) - top;

    first = first < 0 ? 0 : first;
    last = last > rows ? rows : last;
    r.y += first * CODE_ROW;
    r.h = last >= first ? (last - first + 1) * CODE_ROW : 0;
    r.w -= CODE_BAR;
    return r;
}

// Damages what a keystroke changed, from the state a before it to b after it, and the status line,
// which now reports the caret. A keystroke that only scrolled as the caret moved moves the rows
// already drawn, then marks the caret's old and new rows where they now are.
static U0 CodeTypedDamage(class CodeState *a, class CodeState *b)
{
    KitRect r = code_view->area;
    Bool rows = a->offset == b->offset && a->lines == b->lines && a->selected == b->selected &&
                a->error_line == b->error_line && (a->length == b->length || a->tail == b->tail);

    if (rows && a->top != b->top) {
        CodeScrolled(a->top);
    }
    if (rows) {
        r = CodeLines(a->line, b->line);
    }
    kit_damage(r);
    StudioWhere();
    if (status) {
        kit_damage(status->area);
    }
}

// A key or a character for the body. One that the code view takes is followed to the caret, as
// the next draw would, to find what it changed. A key's release changes nothing in the code.
static Bool Typed(KitObject *body, const KitEvent *e)
{
    class CodeState before;
    class CodeState after;

    if (!code_view || (e->kind == KIT_EV_KEY && !e->pressed)) {
        return kit_event(body, e);
    }
    CodeStateOf(&before);
    code_typed = false;
    if (!kit_event(body, e)) {
        return false;
    }
    CodeFit((class CodeView *)code_view);
    CodeStateOf(&after);
    if (!CodeSame(&before, &after)) {
        CodeTypedDamage(&before, &after);
    } else if (code_typed) {
        kit_damage(code_view->area); // a key the code view took for a change the state misses
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
