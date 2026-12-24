/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_KERNEL_TEST_LEND_FIXTURE_H
#define AEVUM_KERNEL_TEST_LEND_FIXTURE_H

/* What the screen-lending tests share (graphics_epoch_test.c and the console switching
 * tests): a lender task on a console of its own, its type-9 events and the console keys. */

#include "test.h"

#define LEND_EVENT(subtype, task) (0x09000000u | ((uint32_t)(task) << 8) | (subtype))

/* Makes a console, makes it the caller's and gives the caller its input. Returns its id. */
int32_t lend_fx_own_console(void);

/* Starts fn on a new console the caller owns, which fn's task takes the input of. */
int32_t lend_fx_spawn_on_console(void (*fn)(void), const char *name, int32_t priority);

/* The caller's next type-9 event within ms, skipping other events, or 0. */
uint32_t lend_fx_event(uint32_t ms);

/* Ctrl+Alt+scancode, pressed and released: 58 is F1, 69 F12. */
void lend_fx_console_key(uint32_t scancode);

/* Sleeps until flag is set, for at most ms. Returns whether it was. */
bool lend_fx_wait(volatile int32_t *flag, uint32_t ms);

/* The state the tests start from: text mode on raster 0. */
void lend_fx_console_display(void);
void lend_fx_tidy(void);
/* A task body: GraphicsAcquire, and its result as the exit code. */
void lend_fx_acquire_exit(void);

void lend_fx_run(void (*fn)(void));

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
