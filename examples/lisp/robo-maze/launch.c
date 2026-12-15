/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "control.h"
#include "demo-start.h"
#include "execution.h"
#include "intro.h"
#include "music.h"

#include <cons32.h>
#include <cons32_compact.h>
#include <kernel.h>
#include <string.h>

static LispWorld world;

LispValue rm_eval(LispWorld *current, const char *text)
{
    LispValue form;
    if (!lisp_read(current, text, &form)) {
        return LISP_NIL;
    }
    return lisp_eval(current, form, LISP_NIL, 0);
}

LispValue rm_binding(LispWorld *current, const char *name)
{
    LispValue symbol = lisp_intern(current, name, (uint32_t)strlen(name));
    return lisp_lookup(current, symbol, LISP_NIL);
}

static bool defined(const char *name)
{
    LispValue key = lisp_intern(&world, name, (uint32_t)strlen(name));
    const LispValue *symbol = lisp_object(&world, key, LISP_SYMBOL);
    return symbol != NULL && symbol[LISP_SYM_FUNCTION] != LISP_UNBOUND;
}

static bool new_game(void)
{
    if (!lisp_init(&world) || !lisp_demo_libraries(&world)) {
        return false;
    }
    LispValue seed = lisp_intern(&world, "*RM-START-SEED*", 15);
    lisp_proclaim_special(&world, seed, lisp_fixnum(TimeEdges() & LISP_FIX_MAX), true);
    return world.error == NULL && lisp_demo_load(&world, "/DEMO/LISP/FACTORY.C32M") &&
           lisp_demo_load(&world, "/DEMO/LISP/PILOT.C32M");
}

/* New and resumed games can execute saved native pilots without the
 * compiler. Older saves may already contain a current compiler. */
bool rm_load_compiler(void)
{
    return defined("%CC-PARAMETER-AT") || lisp_load_compiled(&world, "/LISP/COMP.B2");
}

static int session(void)
{
    enum IntroChoice choice = rm_intro(&world);
    if (choice == INTRO_ERROR) {
        Print("Robo Maze title display unavailable\n");
        return 1;
    }
    if (choice == INTRO_QUIT) {
        return 0;
    }
    bool warm = choice == INTRO_RESUME;
    if (!warm && !new_game()) {
        rm_audio_close();
        Print("Robo Maze startup failed: %s\n", world.error);
        return 1;
    }
    /* Install new entry points in a legacy world without rerunning its factory initializer. */
    if ((warm && !defined("RM-SCAN-OFFSETS") &&
         !lisp_load_compiled(&world, "/DEMO/LISP/FACTORY.C32M")) ||
        (!defined("EVOLVE") && !lisp_demo_load(&world, "/DEMO/LISP/EVOLVE.C32M"))) {
        rm_audio_close();
        Print("Robo Maze modules unavailable: %s\n", world.error);
        return 1;
    }
    return rm_game(&world, warm);
}

static void workshop(void)
{
    TaskForeground(TaskId());
    TaskExit(session());
}

int main(void)
{
    KTaskInfo entry;
    if ((*CONS32_IRQ_ENABLE & (1u << 8)) && CONS32_COMPACT_PROFILE(*CONS32_SYSTEM_FEATURES) &&
        TaskInfo(TaskId(), &entry) == 0 && entry.priority == TASK_INTERACTIVE) {
        int result = rm_audio_run(workshop);
        if (result >= 0) {
            return result;
        }
    }
    return session();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
