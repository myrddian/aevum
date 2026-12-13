/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "basic.h"

#include <cons32.h>
#include <kernel.h>
#include <string.h>

Program program;
Program incoming;
static char source[MAX_LINES * (MAX_INPUT + 2) + 1];

int locate(const Program *code, int number)
{
    int first = 0;
    int end = code->count;
    while (first < end) {
        int mid = (first + end) / 2;
        if (code->lines[mid].number < number) {
            first = mid + 1;
        } else {
            end = mid;
        }
    }
    return first;
}

void edit(Program *code, Parser *p)
{
    int number = line_number(p);
    peek(p);
    if (strlen(p->at) > MAX_TEXT) {
        fail(p, "Line too long");
    }
    if (p->error) {
        return;
    }
    int i = locate(code, number);
    bool exists = i < code->count && code->lines[i].number == number;
    Line *line = &code->lines[i];
    if (!*p->at) {
        if (exists) {
            code->count--;
            memmove(line, line + 1, (code->count - i) * sizeof(Line));
        }
        return;
    }
    if (!exists) {
        if (code->count == MAX_LINES) {
            fail(p, "Program full");
            return;
        }
        memmove(line + 1, line, (code->count - i) * sizeof(Line));
        code->count++;
    }
    line->number = number;
    strcpy(line->text, p->at);
}

bool load(const char *path)
{
    // Stage the new listing so a bad record never destroys the current program.
    int size = FileRead(path, (uint8_t *)source, sizeof(source) - 1);
    if (size < 0) {
        Print("? Cannot read %s (error %d)\n", path, size);
        return false;
    }
    if (size >= (int)sizeof(source)) {
        Print("? File too large\n");
        return false;
    }
    source[size] = 0;
    incoming.count = 0;
    int row = 0;
    char *next = source;
    while (next < source + size) {
        row++;
        Parser p = {next, NULL};
        while (next < source + size && *next != '\r' && *next != '\n') {
            if ((*next < ' ' && *next != '\t') || *next > '~') {
                fail(&p, "Expected ASCII text");
            }
            next++;
        }
        if (next < source + size) {
            char end = *next;
            *next++ = 0;
            if (end == '\r' && *next == '\n') {
                next++;
            }
        }
        if (peek(&p)) {
            edit(&incoming, &p);
        }
        if (p.error) {
            Print("? %s at %s line %d\n", p.error, path, row);
            return false;
        }
    }
    program.count = incoming.count;
    memcpy(program.lines, incoming.lines, incoming.count * sizeof(Line));
    return true;
}

int number_text(int n, char *out)
{
    int count = 0;
    int place = 1;
    while (place * 10 <= n) {
        place *= 10;
    }
    while (place) {
        out[count++] = '0' + n / place;
        n %= place;
        place /= 10;
    }
    return count;
}

bool save(const char *path)
{
    char *out = source;
    for (int i = 0; i < program.count; i++) {
        Line *line = &program.lines[i];
        out += number_text(line->number, out);
        *out++ = ' ';
        int length = strlen(line->text);
        memcpy(out, line->text, length);
        out += length;
        *out++ = '\n';
    }
    int result = FileWrite(path, (uint8_t *)source, out - source);
    if (result < 0) {
        Print("? Cannot write %s (error %d)\n", path, result);
        return false;
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
