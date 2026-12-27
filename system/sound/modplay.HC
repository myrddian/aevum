/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "mod_playback.HC"

#include <string.h>

#define PATH_BYTES 256

static Bool ModPath(char *path)
{
    KTaskInfo task;
    U32 length = 0;
    I32 ch;

    TaskInfo(TaskId(), &task);
    if (task.priority == TASK_BACKGROUND) {
        memcpy(path, DEFAULT_MOD, sizeof(DEFAULT_MOD));
        return true;
    }
    "MOD path [%s]: ", DEFAULT_MOD;
    while ((ch = GetChar()) != '\n' && ch != '\r') {
        if (ch == CTRL_C) {
            "\n";
            return false;
        }
        if ((ch == '\b' || ch == 127) && length != 0) {
            length--;
            aevum_putc('\b');
        } else if (ch >= 32 && ch <= 126 && length < PATH_BYTES - 1) {
            path[length++] = ch;
            aevum_putc(ch);
        }
    }
    "\n";
    if (length == 0) {
        memcpy(path, DEFAULT_MOD, sizeof(DEFAULT_MOD));
    } else {
        path[length] = 0;
    }
    return true;
}

I32 main(I32 argc, U8 **argv)
{
    char path[PATH_BYTES];

    if (argc == 2) {
        return ModPlayFile(argv[1]);
    }
    return ModPath(path) ? ModPlayFile(path) : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
