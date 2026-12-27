/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "lend_fixture.h"

#include "gfx2_fixture.h"

#include "../gfx_device.h"
#include "../graphics_lend.h"

/* The epoch, GraphicsOwned and GraphicsRestores (spec/abi/kernel-v9.md §The epoch, §Exports), and
 * the one-shot raster handoff (spec/abi/kernel-v14.md): a lender offers its screen, a borrower
 * claims it and gives it back by GraphicsReturn or by exiting. */

#define SUBTYPE(event) ((event) & 0xFFu)
#define EVENT_MS 3000u
#define SCANCODE_F1 58u
#define SCANCODE_F12 69u
#define LIST_MARK 0x5Au

static volatile int32_t lender_ready, lender_lent, borrower_ready, borrower_go;
static volatile int32_t lender_back, lender_go;
static volatile bool explicit_return;
static volatile uint32_t lender_checks, borrower_checks, woke_epoch;

/* Each check that fails sets its bit in *checks. */
static void check(volatile uint32_t *checks, uint32_t bit, bool ok)
{
    if (!ok) {
        *checks |= 1u << bit;
    }
}

/* The offer's refusals: HOLD lending is not on this device, an offer needs GraphicsRestores(1)
 * and a value of 0 or 1, and an offer withdrawn with 0 can be made again. */
static void check_offers(void)
{
    check(&lender_checks, 0, GraphicsLend(1) == KERR_INVALID);
    check(&lender_checks, 1, GraphicsYieldOnAcquire(1) == KERR_NOT_FOUND);
    check(&lender_checks, 2, GraphicsRestores(2) == KERR_INVALID && GraphicsRestores(1) == 0);
    check(&lender_checks, 3, GraphicsYieldOnAcquire(2) == KERR_INVALID);
    check(&lender_checks, 4, GraphicsYieldOnAcquire(1) == 0 && GraphicsYieldOnAcquire(0) == 0);
}

/* The lender: claims, offers its raster, sets ONCE with STOP, so no frame runs, and sleeps in
 * GraphicsWait, which only the borrow's epoch rise can end. */
static void lender(void)
{
    check(&lender_checks, 5, GraphicsAcquire() == 0 && GraphicsOwned() == 1);
    ProgramLock();
    check(&lender_checks, 6, GraphicsOwned() == 1);
    ProgramUnlock();
    check_offers();
    check(&lender_checks, 7, GraphicsYieldOnAcquire(1) == 0);
    check(&lender_checks, 8, GraphicsReturn() == KERR_NOT_FOUND && GraphicsOwned() == 1);
    *AEVUM_VIDEO_RASTER = 1;
    AEVUM_GFX2_LIST[1023] = LIST_MARK;
    *AEVUM_GFX2_CONTROL = AEVUM_GFX2_STOP | AEVUM_GFX2_ONCE; /* no frame starts */
    lender_ready = 1;
    GraphicsWait(*AEVUM_GFX2_FRAME_PUBLISHED);
    woke_epoch = GraphicsEpoch();
    check(&lender_checks, 9, SUBTYPE(lend_fx_event(EVENT_MS)) == LEND_LENT);
    check(&lender_checks, 10, GraphicsOwned() == 0);
    lender_lent = 1;
    check(&lender_checks, 11, SUBTYPE(lend_fx_event(EVENT_MS)) == LEND_RETURNED);
    check(&lender_checks, 12, GraphicsOwned() == 1 && *AEVUM_VIDEO_RASTER == 1);
    lender_back = 1;
    lend_fx_wait(&lender_go, EVENT_MS);
    TaskExit(0);
}

/* The borrower finds the device stopped with ONCE released and the working bank as the lender
 * left it. The claim used the offer up, so a second claimant is busy. */
static void borrower(void)
{
    check(&borrower_checks, 0, GraphicsRestores(1) == KERR_NOT_FOUND);
    check(&borrower_checks, 1, GraphicsYieldOnAcquire(1) == KERR_NOT_FOUND);
    check(&borrower_checks, 2, GraphicsAcquire() == 0 && GraphicsOwned() == 1);
    check(&borrower_checks, 3, *AEVUM_GFX2_CONTROL == AEVUM_GFX2_STOP);
    check(&borrower_checks, 4, AEVUM_GFX2_LIST[1023] == LIST_MARK);
    int32_t second = TaskSpawnFn(&lend_fx_acquire_exit, "second", TASK_INTERACTIVE, 1);
    check(&borrower_checks, 5, second > 0 && TaskWait(second) == KERR_BUSY);
    *AEVUM_VIDEO_RASTER = 0;
    borrower_ready = 1;
    lend_fx_wait(&borrower_go, EVENT_MS);
    if (explicit_return) {
        check(&borrower_checks, 6, GraphicsReturn() == 0 && !GraphicsOwned());
        check(&borrower_checks, 7, GraphicsReturn() == KERR_NOT_FOUND);
        check(&borrower_checks, 8, lend_fx_wait(&lender_back, EVENT_MS));
    }
    TaskExit(5);
}

static void reset(void)
{
    lender_ready = lender_lent = borrower_ready = borrower_go = 0;
    lender_back = lender_go = 0;
    lender_checks = borrower_checks = woke_epoch = 0;
}

/* Every event the cycle passes: a first claim, a borrow, a borrower's return and an owner's end
 * with no lender each add 1; a console switch adds 0. The lender asleep in GraphicsWait wakes at
 * the borrow and finds the epoch risen. */
static bool lend_cycle(bool give_back)
{
    reset();
    explicit_return = give_back;
    lend_fx_console_display();
    uint32_t start = GraphicsEpoch();
    bool unowned = GraphicsOwned() == 0;
    int32_t console = ConCreate(0, 0);
    ConChildren(console);
    int32_t a = TaskSpawnFn(&lender, "lender", TASK_INTERACTIVE, 1);
    ConChildren(0);
    bool ready = a > 0 && lend_fx_wait(&lender_ready, EVENT_MS);
    uint32_t claimed = GraphicsEpoch();
    lend_fx_console_key(SCANCODE_F1); /* a console switch and back changes no owner */
    TaskSleep(5u * MS_PER_TICK);
    lend_fx_console_key(SCANCODE_F12);
    TaskSleep(5u * MS_PER_TICK);
    bool switched = GraphicsEpoch() == claimed && graphics_owner() == task_get((uint32_t)a);
    int32_t b = TaskSpawnFn(&borrower, "borrower", TASK_INTERACTIVE, 1);
    bool borrowed = b > 0 && lend_fx_wait(&borrower_ready, EVENT_MS) &&
                    lend_fx_wait(&lender_lent, EVENT_MS);
    uint32_t lent = GraphicsEpoch();
    borrower_go = 1;
    bool returned = TaskWait(b) == 5 && lend_fx_wait(&lender_back, EVENT_MS) &&
                    GraphicsEpoch() == lent + 1u;
    lender_go = 1;
    bool ended = TaskWait(a) == 0 && GraphicsEpoch() == lent + 2u &&
                 !graphics_restores(task_get((uint32_t)a));
    lend_fx_tidy();
    ConFree(console);
    if (lender_checks != 0 || borrower_checks != 0) {
        console_print("lend cycle: lender %x borrower %x\n", lender_checks, borrower_checks);
    }
    return unowned && ready && switched && borrowed && returned && ended &&
           claimed == start + 1u && lent == claimed + 1u && woke_epoch == lent &&
           lender_checks == 0 && borrower_checks == 0;
}

bool test_graphics_epoch_lend(void)
{
    return lend_cycle(false) && lend_cycle(true);
}

static volatile int32_t frame_owner_ready;

static void frame_owner(void)
{
    if (GraphicsAcquire() != 0 || !gfx2_fill_commit(AEVUM_GFX2_ONCE)) {
        TaskExit(90);
    }
    WaitFrame();
    frame_owner_ready = 1;
    for (;;) {
        TaskSleep(10);
    }
}

/* Kernel v9 §Graphics task end on V2: an owner killed while its frame of about 590,000 edges
 * runs leaves STOP set at once and the console's display shown; the frame completes and is
 * published, the device then stays stopped, and the next owner's claim is 0. */
bool test_graphics_owner_end_mid_frame(void)
{
    frame_owner_ready = 0;
    lend_fx_console_display();
    uint32_t published = *AEVUM_GFX2_FRAME_PUBLISHED;
    int32_t id = TaskSpawnFn(&frame_owner, "frameown", TASK_INTERACTIVE, 1);
    bool running = id > 0 && lend_fx_wait(&frame_owner_ready, EVENT_MS) && !gfx_device_quiet();
    bool killed = TaskKill(id) == 0 && TaskWait(id) == -1;
    bool at_once = (*AEVUM_GFX2_CONTROL & AEVUM_GFX2_STOP) != 0 && *AEVUM_MODE == 1 &&
                   *AEVUM_VIDEO_RASTER == 0 && *AEVUM_GFX2_FRAME_PUBLISHED == published;
    gfx_device_settle_on();
    bool published_once = *AEVUM_GFX2_FRAME_PUBLISHED == published + 1u;
    WaitFrame();
    WaitFrame();
    bool stopped = gfx_device_quiet() && *AEVUM_GFX2_FRAME_PUBLISHED == published + 1u;
    int32_t next = TaskSpawnFn(&lend_fx_acquire_exit, "acquirer", TASK_INTERACTIVE, 1);
    bool claimed = next > 0 && TaskWait(next) == 0;
    gfx_device_zero_set();
    return running && killed && at_once && published_once && stopped && claimed;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
