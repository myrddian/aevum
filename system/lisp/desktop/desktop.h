/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_LISP_DESKTOP_H
#define CONS32_LISP_DESKTOP_H

#include "lisp.h"

LispValue lisp_desktop_call(LispWorld *, const char *, LispValue);
LispValue lisp_desktop_method(LispWorld *, const char *, LispValue);
bool lisp_desktop_start(LispWorld *);
bool lisp_desktop_listening(void);
bool lisp_desktop_poll(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
