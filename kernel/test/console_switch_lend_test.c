/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "switch_fixture.h"

#include "../graphics_lend.h"
#include "../vcon.h"

/* Console switching while the screen is offered (spec/abi/kernel-v6.md#console-switching,
 * spec/abi/kernel-v14.md): a borrow while a text console is shown over the lender keeps the
 * lender's own display. */

static volatile int32_t borrowed, lender_offered, lender_texted, lender_back;

static void quick_borrower(void)
{
    borrowed = GraphicsAcquire() == 0;
    TaskExit(0);
}

/* The next type-9 event of subtype within a second, skipping others. */
static bool lend_event(uint32_t subtype, int32_t task)
{
    for (int32_t i = 0; i < 3; i++) {
        if (lend_fx_event(1000) == LEND_EVENT(subtype, task)) {
            return true;
        }
    }
    return false;
}

/* A borrow while a text console is shown over the lender: the lender's own display goes back
 * first, so the borrower's end returns raster 1 with the lender's theme, not text mode. */
static void text_lender(void)
{
    int32_t child;

    lend_fx_own_console();
    GraphicsAcquire();
    switch_fx_take_display();
    GraphicsRestores(1);
    lender_offered = GraphicsYieldOnAcquire(1) == 0;
    switch_fx_function(VCON_SYSTEM);
    lender_texted = switch_fx_text();
    child = lend_fx_spawn_on_console(&quick_borrower, "borrower", TASK_INTERACTIVE);
    TaskWait(child);
    lender_back = lend_event(LEND_RETURNED, child) && switch_fx_theme_holds(switch_fx_theme(4)) &&
                  graphics_owner() == sched_current();
    TaskExit(0);
}

bool test_console_switch_borrow(void)
{
    int32_t id;

    borrowed = lender_offered = lender_texted = lender_back = 0;
    lend_fx_console_display();
    id = TaskSpawnFn(&text_lender, "lender", TASK_INTERACTIVE, 1);
    if (id <= 0 || TaskWait(id) != 0) {
        return false;
    }
    lend_fx_tidy();
    return borrowed && lender_offered && lender_texted && lender_back && graphics_owner() == NULL;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
