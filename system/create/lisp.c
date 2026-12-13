/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "cart.h"
#include "condition.h"
#include "program.h"
#include "runtime.h"
#include <cons32.h>
#include <kernel.h>
#include <string.h>

static LispWorld vm;
static LispValue call, keys[5];

static LispValue button(LispWorld *w, const char *op, LispValue args)
{
    LispValue key;
    if (lisp_take(w, &args, &key) && args == LISP_NIL) {
        for (int i = 0; i < 5; i++) {
            if (key == keys[i]) {
                return (op[0] == 'B' ? btn(i) : tap(i)) ? LISP_TRUE : LISP_NIL;
            }
        }
    }
    return lisp_error(w, "Use :left :right :up :down or :fire");
}

static LispValue title(LispWorld *w, LispValue args)
{
    LispValue value;
    char text[39];
    uint32_t n;
    if (lisp_take(w, &args, &value) && args == LISP_NIL) {
        const LispValue *s = lisp_object(w, value, LISP_STRING);
        if (s && lisp_utf8_string(s, text, sizeof text - 1, &n)) {
            text[n] = 0;
            banner(text);
            return LISP_TRUE;
        }
    }
    return lisp_error(w, "BANNER needs a string of up to 38 bytes");
}

LispValue lisp_application_call(LispWorld *w, const char *op, LispValue args)
{
    if (!strcmp(op, "BTN") || !strcmp(op, "TAP")) {
        return button(w, op, args);
    }
    if (!strcmp(op, "BANNER")) {
        return title(w, args);
    }
    int a[5];
    int n = 0;
    while (args != LISP_NIL) {
        LispValue value;
        if (n == 5 || !lisp_take(w, &args, &value) || (value & 3u)) {
            return lisp_error(w, "Expected integer game arguments");
        }
        a[n++] = lisp_number(value);
    }
    if (n == 0 && !strcmp(op, "TICKS")) {
        return lisp_fixnum(ticks());
    }
    if (n == 1 && !strcmp(op, "COUNT")) {
        return lisp_fixnum(count(a[0]));
    }
    if (n == 2 && !strcmp(op, "TILE")) {
        return lisp_fixnum(tile(a[0], a[1]));
    }
    if (n == 3 && !strcmp(op, "PUT")) {
        put(a[0], a[1], a[2]);
    } else if (n == 1 && !strcmp(op, "TONE")) {
        tone(a[0]);
    } else if (n == 5 && !strcmp(op, "SPR")) {
        spr(a[0], a[1], a[2], a[3], a[4]);
    } else {
        return lisp_error(w, "Wrong number of game arguments");
    }
    return LISP_TRUE;
}

static bool step(void)
{
    lisp_eval(&vm, call, LISP_NIL, 0);
    return vm.error == NULL;
}

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && DirChange(argv[1])) || !lisp_init(&vm)) {
        Print("Cannot open Lisp project\n");
        return 1;
    }
    lisp_condition_start(&vm);
    static const char *names[] = {"LEFT", "RIGHT", "UP", "DOWN", "FIRE"};
    for (int i = 0; i < 5; i++) {
        keys[i] = lisp_keyword(&vm, names[i], strlen(names[i]));
    }
    char path[256];
    const char *dir = DirCurrent();
    LispSourceRun run = {0};
    run.stage = "startup";
    if (strlen(dir) + sizeof "/GAME.LSP" > sizeof path) {
        return 1;
    }
    strcpy(path, dir);
    strcat(path, "/GAME.LSP");
    if (lisp_load_compiled(&vm, "/LISP/COMP.B2") && lisp_load_compiled(&vm, "/LISP/COND.B2") &&
        lisp_load_compiled(&vm, "/LISP/PRE.B2") && lisp_program_eval(&vm, "GAME.LSP", path, &run) &&
        lisp_read(&vm, "(update)", &call) && lisp_root_push(&vm, &call, 1)) {
        run.stage = "update";
        int result = cart_run("WORLD.DAT", step);
        if (!result) {
            return 0;
        }
    }
    Print("GAME.LSP %s: %s\n", run.stage, vm.error ? vm.error : "Cannot run V2 scene");
    return 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
