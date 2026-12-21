/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "term.h"

/* TERM's colours: a text attribute's foreground (bits 3:0) and background (bits 7:4) go through the
 * theme's console colour map (KitTheme.text) to palette indices, with the text panes' contrast rule
 * (system/gui/pane_ink.HC): when both give the same colour, the ink becomes the map's colour 7, else
 * colour 0, else the pane ink and pane roles, else the first theme entry that differs. The desktop
 * compares RGB; TERM knows only palette indices, so here the same colour means the same index, and
 * two entries that hold one RGB are not caught (none do in the shipped themes' maps).
 *
 * A desktop too old to send the map (has_text false) leaves TERM the toolkit roles: colour 0 is the
 * pane role and every other colour the pane ink, so text is ink on paper and attributes with a
 * background other than black show inverse. */

static void colour_map(const struct KitTheme *theme, uint8_t map[16])
{
    for (int32_t i = 0; i < 16; i++) {
        if (theme->has_text) {
            map[i] = theme->text[i];
        } else {
            map[i] = theme->role[i == 0 ? KIT_ROLE_PANE : KIT_ROLE_PANE_INK];
        }
    }
}

/* An ink that differs from bg, by the rule above. */
static uint8_t contrast(const struct KitTheme *theme, const uint8_t map[16], uint8_t bg)
{
    uint8_t inks[4];

    inks[0] = map[7];
    inks[1] = map[0];
    inks[2] = theme->role[KIT_ROLE_PANE_INK];
    inks[3] = theme->role[KIT_ROLE_PANE];
    for (int32_t i = 0; i < 4; i++) {
        if (inks[i] != bg) {
            return inks[i];
        }
    }
    for (int32_t i = 0; i < 16; i++) {
        if (i != bg) {
            return (uint8_t)i;
        }
    }
    return bg;
}

void term_ink_build(const struct KitTheme *theme, TermInk *ink)
{
    uint8_t map[16];

    colour_map(theme, map);
    for (int32_t a = 0; a < TERM_ATTRS; a++) {
        uint8_t fg = map[a & 15];
        uint8_t bg = map[(a >> 4) & 15];
        ink->fg[a] = fg == bg ? contrast(theme, map, bg) : fg;
        ink->bg[a] = bg;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
