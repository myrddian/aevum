/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

#include "term.h"

/* TERM's input: every key and character its view gets goes to the console as the input FIFO's own
 * words (spec/abi/kernel-v5.md#console-input), type 1 for a key and type 7 for a character, so the
 * program reads what it would read in a text pane. A word the console drops (-3, its queue full or
 * no task reading it) is lost, as a text pane's is.
 *
 * Ctrl+Shift+C and Ctrl+Shift+V are TERM's copy and paste, as Linux terminals have them: the key's
 * press, the character a host may send after it (U+0003 for C, as the desktop sends with Ctrl-C) and
 * the key's release stay out of the console. Plain Ctrl+C and Ctrl+V go to the program. */

#define HID_CTRL_LEFT 224u
#define HID_SHIFT_LEFT 225u
#define HID_CTRL_RIGHT 228u
#define HID_SHIFT_RIGHT 229u

#define WORD_KEY 0x01000000u
#define WORD_PRESSED 0x00010000u
#define WORD_CHAR 0x07000000u

#define HID_C 6u
#define HID_V 25u

static uint32_t modifier_bit(uint32_t code)
{
    switch (code) {
    case HID_CTRL_LEFT:
        return 1u;
    case HID_CTRL_RIGHT:
        return 2u;
    case HID_SHIFT_LEFT:
        return 4u;
    case HID_SHIFT_RIGHT:
        return 8u;
    default:
        return 0;
    }
}

/* The character a host may send for the shortcut key's press: the letter, either case, or its
 * control code. */
static bool eaten_char(uint32_t key, uint32_t ch)
{
    uint32_t upper = key == HID_C ? 'C' : 'V';
    return ch == upper || ch == upper + 32u || ch == upper - 64u;
}

/* A key: the modifiers it changes, then the shortcut, or the word for the console. */
static int32_t key_event(TermKeys *keys, const KitEvent *event, uint32_t *word)
{
    uint32_t bit = modifier_bit(event->code);

    keys->held = event->pressed ? keys->held | bit : keys->held & ~bit;
    if (event->pressed && term_keys_ctrl(keys) && term_keys_shift(keys) &&
        (event->code == HID_C || event->code == HID_V)) {
        keys->eaten = event->code;
        return event->code == HID_C ? TERM_KEY_COPY : TERM_KEY_PASTE;
    }
    if (keys->eaten != 0 && event->code == keys->eaten) {
        keys->eaten = event->pressed ? keys->eaten : 0;
        return TERM_KEY_EATEN;
    }
    *word = WORD_KEY | (event->pressed ? WORD_PRESSED : 0) | (event->code & 0xFFFFu);
    return TERM_KEY_PUSHED;
}

int32_t term_keys_event(TermKeys *keys, int32_t console, const KitEvent *event)
{
    uint32_t word;
    int32_t did;

    if (event->kind == KIT_EV_FOCUS && !event->pressed) {
        keys->held = 0; /* the releases of keys held now go elsewhere */
        keys->eaten = 0;
        return TERM_KEY_OTHER;
    }
    if (event->kind == KIT_EV_KEY) {
        did = key_event(keys, event, &word);
    } else if (event->kind == KIT_EV_CHAR) {
        if (keys->eaten != 0 && eaten_char(keys->eaten, event->code)) {
            return TERM_KEY_EATEN;
        }
        word = WORD_CHAR | (event->code & 0xFFFFFFu);
        did = TERM_KEY_PUSHED;
    } else {
        return TERM_KEY_OTHER;
    }
    if (did == TERM_KEY_PUSHED) {
        ConPush(console, word);
    }
    return did;
}

bool term_keys_ctrl(const TermKeys *keys)
{
    return (keys->held & 3u) != 0;
}

bool term_keys_shift(const TermKeys *keys)
{
    return (keys->held & 12u) != 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
