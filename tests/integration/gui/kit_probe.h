/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef KIT_PROBE_H
#define KIT_PROBE_H

#include <stdbool.h>

/* Prints PASS or FAIL with a name, the way kit.py reads the verdicts. */
void report(const char *name, bool ok, const char *detail);

/* The container probes (kit_probe_containers.c). */
void check_containers(void);

/* The control probes (kit_probe_controls.c). */
void check_controls(void);

/* The data view probes (kit_probe_views.c). */
void check_views(void);

/* The pointer routing probes (kit_probe_routing.c). */
void check_routing(void);

/* The window host probes, a desktop client (kit_probe_window.c). Returns the exit code. */
int check_window(void);

/* The dialog probes, a desktop client with the fixture folder /WORK/FD (kit_probe_dialogs.c). */
int check_dialogs(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
