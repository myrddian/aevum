/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <cons32.h>
#include <string.h>

static void print_items(Parser *p)
{
    bool printed = false;
    while (peek(p)) {
        if (string_start(p)) {
            char text[MAX_INPUT + 1];
            string_expression(p, text);
            if (p->error) {
                break;
            }
            cons32_puts(text);
        } else {
            int value = expression(p);
            if (p->error) {
                break;
            }
            Print("%d", value);
        }
        printed = true;
        if (take(p, ',')) {
            cons32_putc(' ');
        } else if (!take(p, ';')) {
            finished(p);
            break;
        }
        if (!peek(p)) {
            return;
        }
    }
    if (printed || !p->error) {
        cons32_putc('\n');
    }
}

static void input(Parser *p)
{
    bool string = string_start(p);
    Cell *cell = reference(p);
    if (!finished(p)) {
        return;
    }
    char line[MAX_INPUT + 1];
    cons32_puts("? ");
    const char *error = NULL;
    if (!read_line(line, &error)) {
        fail(p, "End of input");
    } else if (error) {
        fail(p, error);
    } else if (string) {
        strcpy(cell->text, line);
    } else {
        Parser reply = {line, NULL};
        int value = expression(&reply);
        if (finished(&reply)) {
            cell->number = value;
        } else {
            fail(p, reply.error);
        }
    }
}

static void assign(Parser *p)
{
    keyword(p, "LET");
    bool string = string_start(p);
    Cell *cell = reference(p);
    if (!take(p, '=')) {
        fail(p, "Expected =");
        return;
    }
    if (string) {
        char text[MAX_INPUT + 1];
        string_expression(p, text);
        if (finished(p)) {
            strcpy(cell->text, text);
        }
    } else {
        int value = expression(p);
        if (finished(p)) {
            cell->number = value;
        }
    }
}

void simple_statement(Parser *p)
{
    if (!peek(p) || keyword(p, "REM") || take(p, '\'') || keyword(p, "DATA")) {
        return;
    }
    if (keyword(p, "PRINT") || take(p, '?')) {
        print_items(p);
    } else if (keyword(p, "INPUT")) {
        input(p);
    } else if (keyword(p, "DIM")) {
        dimension(p);
    } else if (keyword(p, "READ")) {
        read_data(p);
    } else if (keyword(p, "RESTORE")) {
        int line = peek(p) ? target_line(p) : 0;
        if (finished(p)) {
            restore_data(line);
        }
    } else if (keyword(p, "RANDOMIZE")) {
        int seed = expression(p);
        if (finished(p)) {
            seed_random(seed);
        }
    } else if (!media_statement(p)) {
        assign(p);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
