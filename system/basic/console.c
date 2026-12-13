/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <cons32.h>
#include <kernel.h>
#include <stddef.h>

// Preserve typeahead for INPUT and the next prompt while watching for Escape.
static int pending[256];
static int head;
static int count;

static int character(void)
{
    int event = GetEvent();
    if (event < 0) {
        return -1;
    }
    controls_event(event);
    if (event == 0x01010029) { // Escape key down
        return 27;
    }
    return (event >> 24) == 7 ? event & 0x1fffff : 0;
}

bool interrupted(void)
{
    if (PipeInput()) {
        return false;
    }
    while (EventAvail()) {
        int c = character();
        if (c == 27 || c == 3) {
            return true;
        }
        if (c > 0 && !screen_active() && count < 256) {
            pending[(head + count) % 256] = c;
            count++;
        }
    }
    return false;
}

static int next_char(void)
{
    if (count == 0) {
        return character();
    }
    int c = pending[head];
    head = (head + 1) % 256;
    count--;
    return c;
}

static void erase_char(void)
{
    int x, y, width;
    ConWhere(&x, &y);
    if (x > 0) {
        cons32_puts("\b \b");
    } else if (y > 0) {
        ConSize(&width, NULL);
        ConGoto(width - 1, y - 1);
        cons32_putc(' ');
        ConGoto(width - 1, y - 1);
    }
}

bool read_line(char *line, const char **error)
{
    int length = 0;
    *error = NULL;
    bool echo = !PipeInput();
    for (;;) {
        int c = next_char();
        if (c < 0 || c == '\n' || c == '\r' || c == 27 || c == 3) {
            line[length] = 0;
            if (echo) {
                cons32_putc('\n');
            }
            if (c == 27 || c == 3) {
                *error = "Break";
            }
            return c >= 0 || length || *error;
        }
        if (c == 0 || *error) {
            continue;
        }
        if (c == '\b' || c == 127) {
            if (length > 0) {
                length--;
                if (echo) {
                    erase_char();
                }
            }
        } else if (length == MAX_INPUT) {
            *error = "Line too long";
        } else if (c == '\t' || (c >= ' ' && c <= '~')) {
            line[length++] = c == '\t' ? ' ' : c;
            if (echo) {
                cons32_putc(line[length - 1]);
            }
        } else {
            *error = "Expected ASCII text";
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
