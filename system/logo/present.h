/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_PRESENT_H
#define LOGO_PRESENT_H

#include <aevum_gui.h>
#include <stdbool.h>

bool open_screen(void);         /* the full screen, for Logo without a desktop */
int present(GuiWindow *window); /* draw the page and show it, in the window or full screen (NULL) */
void present_all(void);         /* the next present sends every row */

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
