/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The code buffer is exactly the text passed to the guest compiler.
class Edit {
    I32 at;
    U8 text[LIMIT + 1];
};

static class Edit undo[12];
static I32 history_at, history_count;

static I32 Start(I32 at)
{
    while (at > 0 && source[at - 1] != '\n') {
        at--;
    }
    return at;
}

static I32 End(I32 at)
{
    while (at < length && source[at] != '\n') {
        at++;
    }
    return at;
}

#include "syntax.HC"

static U0 MoveLine(I32 dir)
{
    I32 start = Start(caret);
    I32 next = dir > 0 ? End(caret) + 1 : start ? Start(start - 1) : -1;
    if (next < 0 || next > length) {
        return;
    }
    I32 end = End(next);
    caret = next + caret - start;
    if (caret > end) {
        caret = end;
    }
}

static U0 Replace(I32 begin, I32 end, const U8 *text, I32 n)
{
    if (n + length - (end - begin) > LIMIT) {
        notice = "CODE LIMIT 8192";
        return;
    }
    class Edit *last = &undo[history_at];
    last->at = caret;
    strcpy(last->text, source);
    history_at = (history_at + 1) % 12;
    if (history_count < 12) {
        history_count++;
    }
    memmove(source + begin + n, source + end, length - end + 1);
    if (n) {
        memcpy(source + begin, text, n);
    }
    stale = true;
    length += n - (end - begin);
    caret = begin + n;
    selected = false;
    notice = "EDITING";
}

static U0 Write(const U8 *text, I32 n)
{
    Replace(selected ? 0 : caret, selected ? length : caret, text, n);
}

static U0 CodeCtrl(I32 key)
{
    static U8 paste[LIMIT];
    if (key == 'A') {
        selected = true;
        notice = "ALL CODE SELECTED";
    } else if (key == 'Z' && history_count) {
        stale = true;
        history_count--;
        history_at = (history_at + 11) % 12;
        strcpy(source, undo[history_at].text);
        length = strlen(source);
        caret = undo[history_at].at;
        selected = false;
        notice = "UNDO";
    } else if (key == 'V') {
        I32 n = gui_clip_read(GUI_CLIP_TEXT, paste, LIMIT);
        if (n <= 0) {
            notice = "NEED TEXT";
            return;
        }
        for (I32 i = 0; i < n; i++) {
            U8 c = paste[i];
            if (c != '\n' && c != '\t' && (c < 32 || c > 126)) {
                notice = "NEED ASCII TEXT";
                return;
            }
        }
        Write(paste, n);
    } else if (key == 'C' || key == 'X') {
        I32 a = selected ? 0 : Start(caret);
        I32 b = selected ? length : End(caret);
        if (b < length) {
            b++;
        }
        GuiClipPart part;
        part.type = GUI_CLIP_TEXT;
        part.data = source + a;
        part.size = b - a;
        if (!gui_clip_copy(&part, 1)) {
            if (key == 'X') {
                Replace(a, b, NULL, 0);
            }
            notice = key == 'X' ? "CUT" : "COPIED";
        }
    }
}

static U0 CodeKey(I32 scan)
{
    if (scan == 76) {
        if (selected || caret < length) {
            Replace(selected ? 0 : caret, selected ? length : caret + 1, NULL, 0);
        }
    } else if (scan == 80 && caret) {
        caret--;
    } else if (scan == 79 && caret < length) {
        caret++;
    } else if (scan == 74) {
        caret = Start(caret);
    } else if (scan == 77) {
        caret = End(caret);
    } else if (scan == 82 || scan == 81) {
        MoveLine(scan == 82 ? -1 : 1);
    } else if (scan == 75 || scan == 78) {
        for (I32 i = 0; i < ROWS - 1; i++) {
            MoveLine(scan == 75 ? -1 : 1);
        }
    }
    selected = false;
}

static U0 CodeChar(I32 c)
{
    U8 ch = c;
    if (c == 8 || c == 127) {
        if (selected || caret) {
            Replace(selected ? 0 : caret - 1, selected ? length : caret, NULL, 0);
        }
    } else if (c == 10 || c == 13) {
        U8 indent[65];
        indent[0] = '\n';
        I32 at = Start(caret);
        I32 n = 1;
        while (!selected && at < caret && n < 65 && source[at] == ' ') {
            indent[n++] = source[at++];
        }
        Write(indent, n);
    } else if (c == 9) {
        Write("    ", 4);
    } else if (c >= 32 && c <= 126) {
        Write(&ch, 1);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
