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

/* These two take a DesktopFile. Launch opens the file at path as how says. Where returns the folder the
 * desktop last asked the file explorer to show, and the user's home folder, with a number in how
 * that changes each time it asks. An explorer that the desktop did not start is told "/" and 0. */
#define DESKTOP_LAUNCH 11u
#define DESKTOP_WHERE 12u

/* How Launch opens a file: by its class (/SYS/CLASSES), in the text editor, as a program, or, for a file
 * on the desktop, as its icon there does. */
#define DESKTOP_AS_CLASS 1u
#define DESKTOP_AS_TEXT 2u
#define DESKTOP_AS_PROGRAM 3u
#define DESKTOP_AS_OBJECT 4u
#define DESKTOP_AS_PROPERTIES 5u /* its Properties window, also for a file on the desktop */

/* The menu command that the desktop posts to the file explorer when Where has a new answer: above those
 * of the explorer's own menus. */
#define DESKTOP_FILES_GO 0xFFFF01u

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

typedef struct DesktopFile {
    char path[256];
    char home[64];
    uint32_t how;
} DesktopFile;

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
