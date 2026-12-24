/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_LIBKIT_TABLE_STATE_H
#define AEVUM_LIBKIT_TABLE_STATE_H

#include "kit_internal.h"

/* The Table's state and geometry, shared by table.c, its events, and table_draw.c. */

#define TABLE_ROW_H 18
#define TABLE_HEAD_H 20
#define TABLE_BAR_W 16
#define TABLE_PAD 4 /* from a column's left edge to its text, and from its text to its right edge */

/* Rows that the owner has and hands over one at a time, so that their number has no limit here. */
typedef struct {
    KitObject base;
    KitTableSource source;
    KitTableColumn columns[KIT_TABLE_COLUMNS];
    int32_t column_count;
    int32_t count, selected, top;
    int32_t marked;                /* the row a drag is over, or -1 */
    int32_t sorted;                /* the column with the arrow, or -1 */
    int32_t press_x, press_y, held; /* the row a left press is held on, or -1 */
    bool descending, active;
    KitObject *bar;
    KitClick click;
} KitTable;

KitRect kit_table_body(const KitTable *t);
int32_t kit_table_shown(const KitTable *t);
bool kit_table_overflows(const KitTable *t);
/* The left edge and the width of column i: one of width 0 has what the others leave. */
int32_t kit_table_column_at(const KitTable *t, int32_t i, int32_t *width);
void kit_table_draw(KitObject *self, KitCanvas *canvas);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
