/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// CREATE v1's editor keys in the code view, by HID code: Delete, the arrows, Home, End and Page Up
// and Down, which move by a view of rows less one. Characters type, Backspace deletes, Enter keeps
// the line's indent and Tab types four spaces. Typing replaces the code after Select All. The
// keys that the studio takes, Ctrl and an Edit letter and F5, never arrive here.
static Bool CodeKey(I32 rows, U32 scan)
{
    if (scan == 76) {
        if (selected || caret < length) {
            Replace(selected ? 0 : caret, selected ? length : caret + 1, NULL, 0);
        }
    } else if (scan == 80) {
        if (caret > 0) {
            caret--;
        }
    } else if (scan == 79) {
        if (caret < length) {
            caret++;
        }
    } else if (scan == 74) {
        caret = Start(caret);
    } else if (scan == 77) {
        caret = End(caret);
    } else if (scan == 82 || scan == 81) {
        MoveLine(scan == 82 ? -1 : 1);
    } else if (scan == 75 || scan == 78) {
        for (I32 i = 0; i < rows - 1; i++) {
            MoveLine(scan == 75 ? -1 : 1);
        }
    } else {
        return false;
    }
    selected = false;
    code_follow = true;
    return true;
}

static Bool CodeChar(U32 c)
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
    } else {
        return false;
    }
    code_follow = true;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
