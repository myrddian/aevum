/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Building and running from the studio, and moving to another project. The window's title names
// the project, so another project gets a new window.
#define STUDIO_NO_WINDOW 1

static U8 project_name[25];

// Builds, and with play runs the game, then shows the diagnostics in the Output pane, which
// comes back into view when the build failed, and marks the first error's line in the code.
static U0 RunBuild(Bool play)
{
    build_failed = false;
    if (play) {
        Build();
    } else {
        Compile();
    }
    control_down = false;
    error_line = build_failed ? FirstError() : 0;
    OutputFill();
    if (build_failed && !output_on) {
        Toggle(&output_on);
    }
    StatusShow(notice);
    StudioDamage();
}

static U0 ProjectReset()
{
    memset(&world, 0, sizeof(world));
    memset(log_rows, 0, sizeof(log_rows));
    length = 0;
    caret = 0;
    top = 0;
    offset = 0;
    changed = false;
    build_failed = false;
    error_line = 0;
    selected = false;
    stale = true;
    source_stamp = 0;
    world_stamp = 0;
    built_stamp = 0;
    play_stamp = 0;
    history_count = 0;
    undo_count = 0;
    bank = 0;
    brush = 1;
    doc_count = 0;
    split_on = false;
    active_pane = 0;
    chosen[0] = -1;
    chosen[1] = -1;
}

static Bool ProjectLoad(const U8 *project, const U8 *mode)
{
    strcpy(project_name, project);
    name = project_name;
    ProjectReset();
    return Project(*mode ? mode : NULL);
}

// Opens next_name, or reopens the project it leaves if that fails. When neither opens, which the
// checks before the switch make rare (a damaged WORLD.DAT, say), it says so on the console CREATE
// was started from and returns false.
static Bool ProjectSwitch()
{
    U8 previous[25];

    strcpy(previous, name);
    kit_window_close(studio);
    studio = NULL;
    SheetsForget();
    status = NULL;
    log_list = NULL;
    if (ProjectLoad(next_name, next_mode)) {
        notice = "PROJECT OPENED";
    } else if (ProjectLoad(previous, "")) {
        notice = "CANNOT OPEN THAT PROJECT";
    } else {
        Print("CREATE cannot open %s, nor reopen %s.\n", next_name, previous);
        return false;
    }
    return StudioOpen();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
