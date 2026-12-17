/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit.h"

/* Console event words: the kind in bits 31:24. Key (1) and button (3) carry a code in bits 15:0 and
 * the pressed bit in bit 16. Motion (2) has x in bits 9:0 and y in bits 19:10. Char (7) has the
 * character in bits 23:0. Menu (10) has a command in bits 23:0. Resize (11) has the width in bits
 * 10:0 and the height in bits 20:11. Theme changed (12) and close request (13) have no payload.
 * Focus (14) has bit 0 set when the window gained the keyboard and clear when it lost it. Buttons 6 and 7 are the
 * wheel's notches up and down, each a press and a release. */

#define WORD_KEY 1u
#define WORD_MOTION 2u
#define WORD_BUTTON 3u
#define WORD_CHAR 7u
#define WORD_MENU 10u
#define WORD_RESIZE 11u
#define WORD_THEME 12u
#define WORD_CLOSE 13u
#define WORD_FOCUS 14u
#define WHEEL_UP 6u
#define WHEEL_DOWN 7u

/* A wheel press is a notch; its release decodes to nothing. */
static bool wheel(uint32_t word, KitEvent *out)
{
    out->kind = KIT_EV_WHEEL;
    out->code = (word & 0xFFFFu) == WHEEL_UP ? 1u : (uint32_t)-1;
    return (word & 0x10000u) != 0;
}

bool kit_decode(uint32_t word, KitEvent *out)
{
    out->x = 0;
    out->y = 0;
    out->code = 0;
    out->pressed = false;
    switch (word >> 24) {
    case WORD_BUTTON:
        if ((word & 0xFFFFu) == WHEEL_UP || (word & 0xFFFFu) == WHEEL_DOWN) {
            return wheel(word, out);
        }
        /* fall through */
    case WORD_KEY:
        out->kind = (word >> 24) == WORD_KEY ? KIT_EV_KEY : KIT_EV_BUTTON;
        out->code = word & 0xFFFFu;
        out->pressed = (word & 0x10000u) != 0;
        return true;
    case WORD_MOTION:
        out->kind = KIT_EV_MOTION;
        out->x = (int32_t)(word & 0x3FFu);
        out->y = (int32_t)((word >> 10) & 0x3FFu);
        return true;
    case WORD_CHAR:
        out->kind = KIT_EV_CHAR;
        out->code = word & 0xFFFFFFu;
        return true;
    case WORD_MENU:
        out->kind = KIT_EV_MENU;
        out->code = word & 0xFFFFFFu;
        return true;
    case WORD_RESIZE:
        out->kind = KIT_EV_RESIZE;
        out->x = (int32_t)(word & 0x7FFu);
        out->y = (int32_t)((word >> 11) & 0x3FFu);
        return true;
    case WORD_THEME:
        out->kind = KIT_EV_THEME;
        return true;
    case WORD_CLOSE:
        out->kind = KIT_EV_CLOSE;
        return true;
    case WORD_FOCUS:
        out->kind = KIT_EV_FOCUS;
        out->pressed = (word & 1u) != 0;
        return true;
    default:
        return false;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
