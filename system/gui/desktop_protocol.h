/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_DESKTOP_PROTOCOL_H
#define CONS32_DESKTOP_PROTOCOL_H

#include <stdint.h>

#define DESKTOP_PORT "desktop.v1"
#define DESKTOP_FIND 1u
#define DESKTOP_INSPECT 2u
#define DESKTOP_OPEN 3u
#define DESKTOP_SHADOW 4u
#define DESKTOP_EVENT 5u
#define DESKTOP_EDIT 6u
#define DESKTOP_ADD_SPRITE 7u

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

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
