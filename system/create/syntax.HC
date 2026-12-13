/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Cache a colour per source byte. Scrolling through a multiline comment
// or a clipped string never changes its interpretation.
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
        return 9;
    }
    if (lisp && c == ':') {
        return 14;
    }
    I32 n = end - start;
    if (n <= 12) {
        U8 token[13];
        memcpy(token, source + start, n);
        token[n] = 0;
        for (I32 i = 0; lisp ? forms[i] != NULL : words[i] != NULL; i++) {
            if (lisp ? Matches(token, forms[i]) : !strcmp(token, words[i])) {
                return 12;
            }
        }
    }
    if (lisp) {
        if (c == '*' && n > 1 && source[end - 1] == '*') {
            return 15;
        }
        while (start && source[start - 1] <= ' ') {
            start--;
        }
        return start && source[start - 1] == '(' ? 10 : 7;
    }
    return source[end] == '(' ? 10 : 7;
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
        U8 color = 6;
        if (lisp ? c == ';' : c == '/' && source[at] == '/') {
            at = End(at);
            color = 13;
        } else if (!lisp && c == '/' && source[at] == '*') {
            at++;
            while (at < length) {
                if (source[at++] == '*' && source[at] == '/') {
                    at++;
                    break;
                }
            }
            color = 13;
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
            color = 11;
        } else if (!lisp && c == '#') {
            at = End(at);
            color = 14;
        } else if (Word(c)) {
            while (at < length && Word(source[at])) {
                at++;
            }
            color = Token(start, at);
        }
        memset(ink + start, color, at - start);
    }
}

static U0 SourceLine(I32 at, I32 end, I32 y, U8 bg)
{
    U8 buf[COLS + 1];
    I32 first = at + offset;
    if (end > first + COLS) {
        end = first + COLS;
    }
    I32 pos = first;
    while (pos < end) {
        U8 color = ink[pos];
        I32 x = 48 + 8 * (pos - first);
        I32 n = 0;
        while (pos < end && ink[pos] == color) {
            buf[n++] = source[pos] == 9 ? ' ' : source[pos];
            pos++;
        }
        buf[n] = 0;
        Text(x, y, buf, color, bg);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
