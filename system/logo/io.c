/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"
#include "words.h"

static void play(Value pitch, Value time, bool note)
{
    int ticks = integer(time);
    bool rest_note = same(text_of(pitch), "REST");
    int value = rest_note ? 0 : integer(pitch);
    if (ticks < 0 || (!rest_note && (note ? (value < 0 || value > 127) : value <= 0))) {
        fail("Check the pitch and duration.");
        return;
    }
    if (!vm.error[0] && ticks) {
        vm.delay = ((uint32_t)ticks * 100u + 5) / 6;
        if (!rest_note) {
            sound(value, note);
        }
    }
}

void resume_read(void)
{
    if (!vm.waiting) {
        return;
    }
    vm.result = vm.waiting == READING ? read_code(answer) : word(answer);
    answer[0] = 0;
    vm.waiting = 0;
    dirty = true;
}

static void music(Frame *f)
{
    Value a = f->arg[0], b = f->arg[1];
    int op = f->op;
    switch (op) {
    case L_WAIT:
        play(word("REST"), a, false);
        break;
    case L_NOTE:
    case L_TONE:
        play(a, b, op == L_NOTE);
        break;
    case L_PLAY:
        if (!list(a)) {
            fail("PLAY needs a list of notes.");
            return;
        }
        if (a > NIL) {
            Value row = first(a);
            if (!list(row) || length_of(row) != 2) {
                fail("Try PLAY [[60 12] [64 12]].");
                return;
            }
            play(first(row), first(rest(row)), true);
            f->kind = PLAYING;
            f->arg[0] = rest(a);
            return;
        }
        break;
    }
    finish(0);
}

void logo_io(Frame *f)
{
    Value a = f->arg[0], v = 0;
    if (f->op == L_WAIT || f->op == L_NOTE || f->op == L_TONE || f->op == L_PLAY) {
        music(f);
        return;
    }
    int op = f->op;
    switch (op) {
    case L_PRINT:
    case L_SHOW:
    case L_TYPE:
        for (int i = 0; i < f->count; i++) {
            if (i) {
                say(" ", false);
            }
            say(display(f->arg[i], op == L_SHOW), false);
        }
        if (op != L_TYPE) {
            say("", true);
        }
        break;
    case L_READWORD:
    case L_READLIST:
    case L_READCHAR:
    case L_ASK:
        if (op == L_ASK) {
            say(display(a, false), true);
        }
        answer[0] = 0;
        if (op == L_READCHAR && key_count) {
            answer[0] = read_key();
            answer[1] = 0;
            v = word(answer);
        } else {
            vm.waiting = op == L_READLIST ? READING : op == L_READCHAR ? LETTER : ASKING;
            dirty = true;
        }
        break;
    case L_KEYPPRED:
        v = logical(key_count > 0);
        break;
    case L_MOUSEPOS:
        v = pair(numeric(mouse_x * UNIT), pair(numeric(mouse_y * UNIT), NIL));
        break;
    case L_BUTTONPRED:
        v = logical(button);
        break;
    case L_SAVE:
    case L_LOAD:
        if (!vm.prompt || vm.depth != 3 || vm.pc > NIL || list(a)) {
            fail("Use SAVE or LOAD alone at the prompt.");
        } else {
            request_file(op == L_LOAD, text_of(a));
        }
        break;
    }
    finish(v);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
