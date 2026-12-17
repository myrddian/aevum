/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The Output pane and the diagnostics in it. A diagnostic that names the source as FILE:LINE: leads
// to its line: the first one is marked in the code after a failed build, and Enter or a double
// click on one shows the code with the caret on that line.

// The line that row names in the source, or 0.
static I32 RowLine(const U8 *row)
{
    I32 n = strlen(code_path);
    const U8 *at = row + n;
    I32 line = 0;
    if (strncmp(row, code_path, n) || *at++ != ':') {
        return 0;
    }
    while (*at >= '0' && *at <= '9') {
        line = line * 10 + *at++ - '0';
    }
    return *at == ':' ? line : 0;
}

static I32 FirstError()
{
    for (I32 i = 0; i < 18; i++) {
        I32 line = RowLine(log_rows[i]);
        if (line) {
            return line;
        }
    }
    return 0;
}

// The List holds the log's rows that are not empty, in order, then the summary.
static U0 OnOutput(KitObject *list, U32 what, I32 item, U0 *owner)
{
    KitValue v;
    if (what != KIT_ACTIVATED) {
        return;
    }
    for (I32 i = 0; i < 18; i++) {
        if (log_rows[i][0] && item-- == 0) {
            v.type = KIT_VALUE_INT;
            v.number = RowLine(log_rows[i]);
            if (v.number && ViewOpen(VIEW_CODE, 0) >= 0 && code_view) {
                kit_set(code_view, KIT_PROP_VALUE, &v);
            }
            return;
        }
    }
}

// The Build tab lists the last build's compiler, linker or Lisp diagnostics, and after a failure
// a summary line.
static U0 OutputFill()
{
    if (!log_list) {
        return;
    }
    kit_list_clear(log_list);
    for (I32 i = 0; i < 18; i++) {
        if (log_rows[i][0]) {
            kit_list_add(log_list, log_rows[i], KIT_ICONS);
        }
    }
    if (build_failed) {
        kit_list_add(log_list, "Build failed", KIT_ICONS);
    }
}

static KitObject *OutputPane()
{
    KitObject *tabs = kit_create("Tabs", NULL, NULL, 0);

    log_list = kit_create("List", &OnOutput, NULL, 0);
    OutputFill();
    kit_tabs_add(tabs, "Build", log_list, false);
    return tabs;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
