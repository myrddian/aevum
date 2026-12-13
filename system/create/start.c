/* Copyright (c) 2026 Enzo Reyes.
 * GNU GPL version 3 or later. No warranty.
 * See LICENSE for the terms.
 */

#include <cart.h>

// Gem Run. Collect every pink gem.
// Try changing the start or the wall rule.
static int x = 1, y = 1;

void update(void)
{
    int dx = tap(RIGHT) - tap(LEFT);
    int dy = tap(DOWN) - tap(UP);
    int next = tile(x + dx, y + dy);
    if (next != 1 && next != 3) {
        x += dx;
        y += dy;
    }
    if (tile(x, y) == 2) {
        put(x, y, 0);
        tone(72 + count(2) % 8);
    }
    spr(0, 0, x * 8, y * 8, -1);
    if (count(2) == 0) {
        banner("ALL GEMS FOUND!   Q TO EXIT");
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
