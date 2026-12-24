/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_DESKTOP_PROTOCOL_H
#define AEVUM_DESKTOP_PROTOCOL_H

#include <stdint.h>

#define DESKTOP_PORT "desktop.v1"
#define DESKTOP_FIND 1u
#define DESKTOP_INSPECT 2u
#define DESKTOP_OPEN 3u
#define DESKTOP_SHADOW 4u
#define DESKTOP_EVENT 5u
#define DESKTOP_EDIT 6u
#define DESKTOP_ADD_SPRITE 7u
/* These three take a DesktopEntry, by the path of the object's file. */
#define DESKTOP_READ 8u
#define DESKTOP_CHANGE 9u
#define DESKTOP_ACTIVATE 10u

/* The desktop's pictures in order, as GUI_STOCK_OBJECTS has them. An icon of any other name shows the
 * blank page, whose own name is empty. */
#define DESKTOP_ICONS 8
#define DESKTOP_ICON_BLANK 6
#define DESKTOP_ICON_NAMES {"shell", "files", "paint", "music", "settings", "lisp", "", "logo"}

// One buffer per synchronous request. Only the handle goes through the
// port. The GUI copies inputs before use and returns a snapshot on success.
typedef struct DesktopRecord {
    char id[128];
    char folder[128];
    uint32_t stamp;
    char kind[16];
    char path[128];
    char target[128];
    char label[41];
    char resolved[128];
} DesktopRecord;

// Read takes path. Change takes path, the stamp Read gave, name and icon. Activate takes path and
// stamp. Each returns the whole entry as the desktop then has it.
typedef struct DesktopEntry {
    char path[128];
    uint32_t stamp;
    uint32_t editable; // Change can be used: a descriptor that is not broken
    char name[41];
    char icon[16];
    char id[128];
    char kind[16];
    char target[128]; // what it opens, for a shadow what its object opens
    char points[41];  // the name of a shadow's object
    char error[24];   // why it is broken, or empty
} DesktopEntry;

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
