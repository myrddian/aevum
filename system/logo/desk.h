/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_DESK_H
#define LOGO_DESK_H

#include "studio.h"

#define DESK PATH "DESK"
#define THUMB_W 96
#define THUMB_H 64
typedef struct {
    uint32_t magic, check;
    char name[40];
    uint8_t thumb[THUMB_W * THUMB_H];
} Cover;

bool read_cover(const char *path, Cover *cover);
bool restore_page(const char *path);
bool write_page(const char *path);
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
