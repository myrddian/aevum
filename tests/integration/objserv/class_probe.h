/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CLASS_PROBE_H
#define CLASS_PROBE_H

#include <stdbool.h>

/* Writes a valid program class to /SYS/CLASSES/file. Returns whether it could, after saying so. */
bool add(const char *name, const char *file, const char *suffixes);

/* server_verbs.c. rescanning says whether the word rescan follows the verb. */
void serve(const char *verb, bool rescanning);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
