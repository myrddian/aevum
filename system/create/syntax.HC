/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Cache a theme role per source byte. Scrolling through a multiline comment
// or a clipped string never changes its interpretation. Each kind of token
// takes a role that shows on the pane in every theme.
#define INK_PLAIN KIT_ROLE_PANE_INK
#define INK_KEYWORD KIT_ROLE_FACE
#define INK_CALL KIT_ROLE_ACCENT
#define INK_NUMBER KIT_ROLE_STOP
#define INK_STRING KIT_ROLE_GO
#define INK_COMMENT KIT_ROLE_BAR
#define INK_SPECIAL KIT_ROLE_CHIP
#define CODE_COLS_MAX 128

static U8 ink[LIMIT];
static Bool stale = true;

static Bool Digit(I32 c)
{
    return c >= '0' && c <= '9';
}

static Bool Word(I32 c)
{
    if (lisp) {
        return c > ' ' && !strchr("();\"'`,", c);
    }
    return c == '_' || Digit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static U8 Token(I32 start, I32 end)
{
    static const U8 *forms[] = {
        "DEFUN", "DEFPARAMETER", "DEFVAR", "DEFMACRO", "LAMBDA", "LET", "LET*", "IF", "COND",
        "WHEN", "UNLESS", "SETQ", "SETF", "PROGN", "AND", "OR", "NOT", "NIL", "T", NULL
    };
    static const U8 *words[] = {
        "static", "int", "char", "const", "void", "if", "else", "for", "while", "do", "switch",
        "return", "break", "continue", "case", "struct", "enum", "typedef", "unsigned", "bool",
        "U0", "U8", "I8", "I16", "U16", "I32", "U32", "Bool", "class", "true", "false", NULL
    };
    I32 c = source[start];
    if (Digit(c) || (lisp && (c == '-' || c == '+') && Digit(source[start + 1]))) {
        return INK_NUMBER;
    }
    if (lisp && c == ':') {
        return INK_SPECIAL;
    }
    I32 n = end - start;
    if (n <= 12) {
        U8 token[13];
        memcpy(token, source + start, n);
        token[n] = 0;
        for (I32 i = 0; lisp ? forms[i] != NULL : words[i] != NULL; i++) {
            if (lisp ? Matches(token, forms[i]) : !strcmp(token, words[i])) {
                return INK_KEYWORD;
            }
        }
    }
    if (lisp) {
        if (c == '*' && n > 1 && source[end - 1] == '*') {
            return INK_SPECIAL;
        }
        while (start && source[start - 1] <= ' ') {
            start--;
        }
        return start && source[start - 1] == '(' ? INK_CALL : INK_PLAIN;
    }
    return source[end] == '(' ? INK_CALL : INK_PLAIN;
}

static U0 Highlight()
{
    if (!stale) {
        return;
    }
    stale = false;
    I32 at = 0;
    while (at < length) {
        I32 start = at++;
        I32 c = source[start];
        U8 color = INK_PLAIN;
        if (lisp ? c == ';' : c == '/' && source[at] == '/') {
            at = End(at);
            color = INK_COMMENT;
        } else if (!lisp && c == '/' && source[at] == '*') {
            at++;
            while (at < length) {
                if (source[at++] == '*' && source[at] == '/') {
                    at++;
                    break;
                }
            }
            color = INK_COMMENT;
        } else if (c == '"' || (!lisp && c == 39)) {
            while (at < length && (lisp || source[at] != '\n')) {
                I32 next = source[at++];
                if (next == c) {
                    break;
                }
                if (next == 92 && at < length) {
                    at++;
                }
            }
            color = INK_STRING;
        } else if (!lisp && c == '#') {
            at = End(at);
            color = INK_SPECIAL;
        } else if (Word(c)) {
            while (at < length && Word(source[at])) {
                at++;
            }
            color = Token(start, at);
        }
        memset(ink + start, color, at - start);
    }
}

// Whether a token role draws in the pane's ink or paper colour, as every role does in a two-colour
// theme such as WORK.
static Bool Blends(KitCanvas *canvas, U8 role)
{
    U8 color = canvas->theme->role[role];
    return color == canvas->theme->role[INK_PLAIN] || color == canvas->theme->role[KIT_ROLE_PANE];
}

// Draws one run in its role on bg. Where that role would not show apart from plain text, keywords
// and comments draw inverted, in the pane's colour on the role, and the other tokens plain.
static U0 SourceRun(KitCanvas *canvas, I32 x, I32 y, const U8 *text, U8 role, U8 bg)
{
    if (role != INK_PLAIN && Blends(canvas, role)) {
        if (role == INK_KEYWORD || role == INK_COMMENT) {
            kit_text(canvas, x, y, text, KIT_ROLE_PANE, role);
            return;
        }
        role = INK_PLAIN;
    }
    kit_text(canvas, x, y, text, role, bg);
}

// Draws the source from at to end, from column offset on and at most cols columns, at x and y as
// runs of one role over bg, or all in fg unless fg is -1. A tab shows as a space.
static U0 SourceLine(KitCanvas *canvas, I32 at, I32 end, I32 x, I32 y, I32 cols, U8 bg, I32 fg)
{
    U8 buf[CODE_COLS_MAX + 1];
    I32 first = at + offset;
    if (cols > CODE_COLS_MAX) {
        cols = CODE_COLS_MAX;
    }
    if (end > first + cols) {
        end = first + cols;
    }
    I32 pos = first;
    while (pos < end) {
        U8 color = ink[pos];
        I32 left = x + 8 * (pos - first);
        I32 n = 0;
        while (pos < end && ink[pos] == color) {
            buf[n++] = source[pos] == 9 ? ' ' : source[pos];
            pos++;
        }
        buf[n] = 0;
        if (fg < 0) {
            SourceRun(canvas, left, y, buf, color, bg);
        } else {
            kit_text(canvas, left, y, buf, fg, bg);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
