/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "basic.h"

#include <string.h>

// Skip a condition without evaluating it. The editor uses the same token boundaries
// as the interpreter and never evaluates an expression while renumbering.
static bool after_if(Parser *p)
{
    if (!keyword(p, "IF")) {
        return false;
    }
    bool quoted = false;
    while (*p->at) {
        if (*p->at == '"') {
            quoted = !quoted;
        } else if (!quoted) {
            if (*p->at == ':') {
                break;
            }
            if (letter(*p->at)) {
                if (keyword(p, "THEN")) {
                    return true;
                }
                while (letter(*p->at) || digit(*p->at) || *p->at == '_') {
                    p->at++;
                }
                continue;
            }
        }
        p->at++;
    }
    return false;
}

static const char *separator(const char *text)
{
    Parser scan = {text, NULL};
    after_if(&scan);
    if (keyword(&scan, "REM") || peek(&scan) == '\'') {
        return text + strlen(text);
    }
    bool quoted = false;
    for (; *text; text++) {
        if (*text == '"') {
            quoted = !quoted;
        } else if (!quoted && *text == ':') {
            break;
        }
    }
    return text;
}

const char *split_statement(const char *text, char *out)
{
    const char *end = separator(text);
    memcpy(out, text, end - text);
    out[end - text] = 0;
    return *end ? end + 1 : end;
}

void fetch(Position *pos, char *out)
{
    const char *text = program.lines[pos->line].text;
    const char *next = split_statement(text + pos->offset, out);
    if (*next) {
        pos->offset = next - text;
    } else {
        pos->line++;
        pos->offset = 0;
    }
}

// Find the literal destination, if any, in one isolated statement.
static const char *destination(Parser *p)
{
    bool conditional = after_if(p);
    if (keyword(p, "RESTORE")) {
        if (!peek(p)) {
            return NULL;
        }
    } else if (!(conditional && digit(peek(p))) && !keyword(p, "GOTO") && !keyword(p, "GOSUB")) {
        return NULL;
    }
    return peek(p) == '@' ? NULL : p->at;
}

static bool append(char *out, const char *s, int length)
{
    int used = strlen(out);
    if (length > MAX_TEXT - used) {
        return false;
    }
    memcpy(out + used, s, length);
    out[used + length] = 0;
    return true;
}

static const char *rewrite(char *out, const char *text, int start, int step)
{
    Parser p = {text, NULL};
    const char *target = destination(&p);
    if (!target) {
        return append(out, text, strlen(text)) ? NULL : "Line too long";
    }
    int old = line_number(&p);
    const char *tail = p.at;
    if (!finished(&p)) {
        return p.error;
    }
    int index = locate(&program, old);
    if (index == program.count || program.lines[index].number != old) {
        return "No such line";
    }
    char digits[5];
    int length = number_text(start + step * index, digits);
    if (!append(out, text, target - text) || !append(out, digits, length) ||
        !append(out, tail, strlen(tail))) {
        return "Line too long";
    }
    return NULL;
}

void renumber(Parser *p)
{
    int start = peek(p) ? line_number(p) : 10;
    int step = take(p, ',') ? line_number(p) : 10;
    if (!finished(p)) {
        return;
    }
    if (start + (program.count - 1) * step > MAX_NUMBER) {
        fail(p, "Line number overflow");
        return;
    }
    for (int i = 0; i < program.count; i++) {
        Line *line = &incoming.lines[i];
        line->number = start + step * i;
        line->text[0] = 0;
        const char *text = program.lines[i].text;
        while (*text) {
            char part[MAX_TEXT + 1];
            const char *next = split_statement(text, part);
            const char *error = rewrite(line->text, part, start, step);
            if (error) {
                fail(p, error);
                return;
            }
            if (next - text > (int)strlen(part) && !append(line->text, ":", 1)) {
                fail(p, "Line too long");
                return;
            }
            text = next;
        }
    }
    memcpy(program.lines, incoming.lines, program.count * sizeof(Line));
    changed();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
