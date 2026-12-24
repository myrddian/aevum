/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

#include "../pause.h"

#include <string.h>

static int32_t selected_count;
static char **selected;

int32_t probe_selected(const char *name)
{
    for (int32_t i = 0; i < selected_count; i++) {
        if (strcmp(selected[i], name) == 0) {
            return 1;
        }
    }
    return selected_count == 0;
}

int32_t probe_show(const char *name)
{
    OK(gfx_present(NULL));
    Print("show %s\n", name);
    probe_pause();
    return 0;
}

int32_t main(int argc, char **argv)
{
    selected_count = argc - 1;
    selected = argv + 1;

    int32_t result = probe_sessions();
    if (result) {
        Print("LIBGFX session check %d\n", result);
        return 1;
    }
    result = probe_drawing();
    if (result) {
        Print("LIBGFX drawing check %d\n", result);
        return 1;
    }
    result = probe_text();
    if (result) {
        Print("LIBGFX text check %d\n", result);
        return 1;
    }
    Print("LIBGFX core checks passed\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
