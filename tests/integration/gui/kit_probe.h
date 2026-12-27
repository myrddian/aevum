/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef KIT_PROBE_H
#define KIT_PROBE_H

#include <stdbool.h>
#include <stdint.h>

#include "kit.h"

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

/* kit_query on built-in and custom classes (kit_probe_query.c). */
void check_query(void);

/* The window host probes, a desktop client (kit_probe_window.c). Returns the exit code. */
int check_window(void);
void check_damage(void);

/* Table, and Popup in a window of its own (kit_probe_table.c). */
void check_table(void);
void check_popup(void);

/* Scrolling by moving pixels (kit_probe_scroll.c). */
void check_scroll(void);

/* Canvas calls recorded as draw commands, on an in-memory canvas (kit_probe_record.c). */
void check_record(void);

/* kit_text_styled and the console colour map, on an in-memory canvas (kit_probe_styled.c). */
void check_styled(void);

/* A window drawing with lists through a fake desktop, against one in pixels (kit_probe_lists.c). */
void check_lists(void);

/* A window drawing with lists that sleeps through a full queue and a loan (kit_probe_expose.c). */
int check_expose(void);

/* The theme stamp check of the window host, a desktop client (kit_probe_window.c). */
int check_theme_poll(void);

/* The dialog probes, a desktop client with the fixture folder /WORK/FD (kit_probe_dialogs.c). */
int check_dialogs(void);

/* Shared by the dialog probe files: notifications from the dialog under test (set note on it), and
 * helpers feeding event words to a window of 400 x 300. */
extern int32_t dlg_activated, dlg_closed, dlg_command;
void dlg_note(KitObject *object, uint32_t what, int32_t command, void *owner);
KitWindow *dlg_opened(const char *name);
KitObject *dlg_file(KitWindow *kw, const char *path, bool save);
void dlg_click(KitWindow *kw, int32_t x, int32_t y);
void dlg_click_ok(KitWindow *kw, KitObject *dialog);
void dlg_tap(KitWindow *kw, uint32_t code);
void dlg_type(KitWindow *kw, const char *text);
bool dlg_text_is(KitObject *dialog, const char *want);

/* The edge cases and save mode (kit_probe_edges.c), and the live theme change, a desktop client
 * (kit_probe_edges.c). */
void check_dialog_edges(void);
int check_dialog_live(void);

/* Every class placed into a tiny area (kit_probe_resize.c), and the resize and theme probes of the
 * window host, a desktop client (kit_probe_sizing.c). Returns the exit code. */
void check_tiny_place(void);
int check_sizing(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
