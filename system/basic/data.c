/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "basic.h"

#include <string.h>

static Position cursor;
static char buffer[MAX_TEXT + 1];
static const char *remaining;

void restore_data(int line)
{
    cursor.line = line;
    cursor.offset = 0;
    remaining = NULL;
}

static bool find_data(void)
{
    while (!remaining && cursor.line < program.count) {
        fetch(&cursor, buffer);
        Parser scan = {buffer, NULL};
        if (keyword(&scan, "DATA")) {
            remaining = scan.at;
        }
    }
    return remaining != NULL;
}

static void read_item(Parser *p)
{
    bool string = string_start(p);
    Cell *cell = reference(p);
    if (!cell) {
        return;
    }
    if (!find_data()) {
        fail(p, "Out of DATA");
        return;
    }
    Parser item = {remaining, NULL};
    char text[MAX_INPUT + 1];
    int number = 0;
    if (string) {
        string_literal(&item, text);
    } else {
        number = literal(&item);
    }
    bool more = take(&item, ',');
    if (!more) {
        finished(&item);
    }
    if (item.error) {
        fail(p, item.error);
        return;
    }
    remaining = more ? item.at : NULL;
    if (string) {
        strcpy(cell->text, text);
    } else {
        cell->number = number;
    }
}

void read_data(Parser *p)
{
    do {
        read_item(p);
    } while (!p->error && take(p, ','));
    finished(p);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
