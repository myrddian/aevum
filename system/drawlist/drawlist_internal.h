/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef DRAWLIST_INTERNAL_H
#define DRAWLIST_INTERNAL_H

#include "drawlist.h"

/* The words of the longest command but TEXT. */
#define DL_WORDS_MAX 9

/* One command, c[0] its header: whether its operands are well formed. It reads c[0] to
 * c[DL_WORDS_MAX - 1] at most, and only those the header counts. */
bool dl_command_ok(const DlTarget *t, const uint32_t *c);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
