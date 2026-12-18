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
 * no task reading it) is lost, as a text pane's is. */

#define HID_CTRL_LEFT 224u
#define HID_SHIFT_LEFT 225u
#define HID_CTRL_RIGHT 228u
#define HID_SHIFT_RIGHT 229u

#define WORD_KEY 0x01000000u
#define WORD_PRESSED 0x00010000u
#define WORD_CHAR 0x07000000u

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

bool term_keys_event(TermKeys *keys, int32_t console, const KitEvent *event)
{
    uint32_t word;

    if (event->kind == KIT_EV_KEY) {
        uint32_t bit = modifier_bit(event->code);
        keys->held = event->pressed ? keys->held | bit : keys->held & ~bit;
        word = WORD_KEY | (event->pressed ? WORD_PRESSED : 0) | (event->code & 0xFFFFu);
    } else if (event->kind == KIT_EV_CHAR) {
        word = WORD_CHAR | (event->code & 0xFFFFFFu);
    } else {
        return false;
    }
    ConPush(console, word);
    return true;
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
