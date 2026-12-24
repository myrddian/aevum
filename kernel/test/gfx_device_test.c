/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_fixture.h"
#include "lend_fixture.h"

#include "../gfx_device_internal.h"
#include "../irq_span.h"
#include "../seq_internal.h"
#include "../vcon.h"

/* The kernel's device layer (kernel/gfx_device*.c, spec/abi/kernel-v9.md) on the Graphics V2
 * device. */

#define SYSTEM_FEATURES 0xF005E018u
#define STEP_CLOCKS 4000u /* a lock span's step, as the borrow's (graphics_lend.c) */
#define OWNER_EXIT 23
#define LOG_WIDTH 80
#define LOG_LINE "graphics: the device has not settled in 64 frames; still waiting"

bool test_gfx_device_detect(void)
{
    uint32_t features = 0;

    if (seq_available()) {
        __builtin_mmio_read32((const volatile uint32_t *)SYSTEM_FEATURES, &features);
    }
    return gfx_device_v2 == ((features & AEVUM_FEATURE_GRAPHICS_V2) != 0);
}

/* A graphics owner that runs ONCE with STOP clear and shows its 1024 x 768 raster, then exits, or
 * traps when owner_traps is set. */
static volatile bool owner_traps;

static void v2_owner(void)
{
    if (GraphicsAcquire() != 0) {
        TaskExit(90);
    }
    *AEVUM_GFX2_CONTROL = AEVUM_GFX2_ONCE;
    *AEVUM_MODE = 0;
    *AEVUM_VIDEO_RASTER = 1;
    if (owner_traps) {
        TaskExit(*(const volatile int32_t *)UNMAPPED);
    }
    TaskExit(OWNER_EXIT);
}

static void acquirer(void)
{
    TaskExit(GraphicsAcquire());
}

static int32_t run_task(void (*fn)(void), const char *name)
{
    int32_t id = TaskSpawnFn(fn, name, TASK_BACKGROUND, 1);

    return id > 0 ? TaskWait(id) : -100;
}

/* Whether the end of the owner, by its exit or by a trap, stops the device, gives the console its
 * display and leaves the screen to the next claim. */
static bool owner_end_releases(bool traps)
{
    owner_traps = traps;
    lend_fx_console_display();
    if (run_task(&v2_owner, "v2owner") != (traps ? -1 : OWNER_EXIT)) {
        return false;
    }
    bool released = *AEVUM_GFX2_CONTROL == AEVUM_GFX2_STOP && *AEVUM_MODE == 1 &&
                    *AEVUM_VIDEO_RASTER == 0;
    return released && run_task(&acquirer, "acquirer") == 0;
}

bool test_gfx_device_release_v2(void)
{
    return owner_end_releases(false) && owner_end_releases(true);
}

/* The settle of a device that never quiets, printing on a console of LOG_WIDTH x 3: false, with
 * ruling K5's line on the first row and nothing on the second. */
static bool settle_logs_once(void)
{
    uint8_t cells[LOG_WIDTH * 3 * VCON_CELL_BYTES];
    Task *self = sched_current();
    VConsole *saved = self->vcon;
    int32_t id = ConCreate(LOG_WIDTH, 3);

    if (id <= 0) {
        return false;
    }
    self->vcon = vcon_get(id);
    bool settled = gfx_device_settle();
    self->vcon = saved;
    ConCells(id, cells, sizeof cells);
    bool once = cells[LOG_WIDTH * VCON_CELL_BYTES] != LOG_LINE[0];
    for (uint32_t i = 0; LOG_LINE[i] != '\0'; i++) {
        once = once && cells[i * VCON_CELL_BYTES] == (uint8_t)LOG_LINE[i];
    }
    return ConFree(id) == 0 && !settled && once;
}

/* The fixture's frame of about 590,000 edges runs: the settle returns true after its
 * publication, not before.
 * A list that runs at every vertical blank never lets the device be quiet: false after 64 blanks,
 * with one line printed, and quiet once a release has stopped it. */
bool test_gfx_device_settle_v2(void)
{
    uint32_t published = *AEVUM_GFX2_FRAME_PUBLISHED;
    if (!gfx2_fill_commit(AEVUM_GFX2_ONCE)) {
        return false;
    }
    WaitFrame();
    bool running = !gfx_device_quiet() && *AEVUM_GFX2_FRAME_PUBLISHED == published;
    bool once = gfx_device_settle() && *AEVUM_GFX2_FRAME_PUBLISHED == published + 1u;
    if (!running || !once || !gfx2_fill_commit(0)) {
        return false;
    }
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    bool free_running = settle_logs_once() && *AEVUM_VIDEO_FRAME - frame >= GFX_SETTLE_FRAMES;
    gfx_device_release();
    bool stopped = gfx_device_settle() && gfx_device_quiet();
    gfx_device_zero_set();
    return free_running && stopped;
}

static bool bank_zero(volatile uint32_t *bank, uint32_t words)
{
    for (uint32_t i = 0; i < words; i++) {
        if (bank[i] != 0) {
            return false;
        }
    }
    return true;
}

/* The clocks of one zero step with interrupts off. */
static uint32_t step_clocks(void)
{
    uint32_t start, end;

    kernel_lock();
    SPAN_CLOCK(start);
    gfx_v2_zero_step(AEVUM_GFX2_SLOT(0), GFX_ZERO_STEP_WORDS);
    SPAN_CLOCK(end);
    kernel_unlock();
    return end - start;
}

bool test_gfx_device_zero_set(void)
{
    uint32_t clocks = step_clocks();

    AEVUM_GFX2_SLOT(0)[0] = 0xA5u;
    AEVUM_GFX2_SLOT(100)[7] = 0xA5u;
    AEVUM_GFX2_SLOT(255)[15] = 0xA5u;
    AEVUM_GFX2_LIST[0] = 0xA5u;
    AEVUM_GFX2_LIST[1023] = 0xA5u;
    gfx_device_zero_set();
    return clocks < STEP_CLOCKS &&
           bank_zero(AEVUM_GFX2_SLOT(0), AEVUM_GFX2_SLOTS * AEVUM_GFX2_SLOT_WORDS) &&
           bank_zero(AEVUM_GFX2_LIST, AEVUM_GFX2_LIST_WORDS);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
