/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The session's setup besides the screen: the user's home directory and the rescue console.

// Makes the directory at path unless it is there, logging a failure.
static U0 DirEnsure(U8 *path)
{
    KFileStat stat;
    I32 result;

    if (FileStat(path, &stat) == 0 && stat.is_dir) {
        return;
    }
    result = DirMake(path);
    if (result != 0) {
        "GUI home error %s %d\n", path, result;
    }
}

// /HOME/<user>/ and its BIN/, made when missing.
static U0 HomeMake(class GuiState *g)
{
    U8 bin[GUI_PATH_MAX];

    strcpy(g->home, "/HOME/");
    strcat(g->home, g->user);
    strcpy(bin, g->home);
    strcat(bin, "/BIN");
    DirEnsure("/HOME");
    DirEnsure(g->home);
    DirEnsure(bin);
}

// The rescue SHELL (ruling R1): a console of 80 x 30 that the GUI owns, the first it makes and so
// console 2, with SHELL as its reader.
static U0 RescueStart(class GuiState *g)
{
    I32 task;

    g->rescue = ConCreate(80, 30);
    if (g->rescue < 0) {
        "GUI rescue error %d\n", g->rescue;
        return;
    }
    ConChildren(g->rescue);
    task = TaskRunWith(GUI_SHELL, NULL, TASK_INTERACTIVE, 0);
    ConChildren(0);
    if (task < 0) {
        "GUI rescue error %d\n", task;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
