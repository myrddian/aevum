/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "test.h"

#define ORIGIN AEVUM_PACK_XY(-4, 2)
#define CLIP_ORIGIN AEVUM_PACK_XY(8, 6)
#define CLIP_SIZE AEVUM_PACK_XY(613, 409)
#define HIRES_FILL_EDGES 792608u
#define GLYPH_CELL 0x1F041u /* 'A' in colour 241 on 1 */

static volatile bool owner_started;
static volatile uint32_t trapped;

static void prepare_console(void)
{
    *AEVUM_MODE = 1;
    *AEVUM_VIDEO_RASTER = 0;
    *AEVUM_PRESENT_CONTROL = 0;
    *AEVUM_PRESENT_ORIGIN = ORIGIN;
    *AEVUM_PRESENT_CLIP_ORIGIN = CLIP_ORIGIN;
    *AEVUM_PRESENT_CLIP_SIZE = CLIP_SIZE;
    *AEVUM_PRESENT_KEY = 15;
    *AEVUM_GLYPH_CONTROL = 0;
    AEVUM_GLYPH_MAP[5] = 0;
}

static bool console_restored(void)
{
    return *AEVUM_MODE == 1 && *AEVUM_VIDEO_RASTER == 0 && *AEVUM_PRESENT_CONTROL == 0 &&
           *AEVUM_PRESENT_ORIGIN == ORIGIN && *AEVUM_PRESENT_CLIP_ORIGIN == CLIP_ORIGIN &&
           *AEVUM_PRESENT_CLIP_SIZE == CLIP_SIZE && *AEVUM_PRESENT_KEY == 15 &&
           *AEVUM_SCENE_COPPER == 0 && *AEVUM_DISPLAY_COPPER == 0 &&
           *AEVUM_RASTER_BUFFER_CONTROL == 0 && *AEVUM_GLYPH_CONTROL == 0;
}

static void use_graphics(void)
{
    if (GraphicsAcquire() != 0) {
        TaskExit(90);
    }
    *AEVUM_MODE = 0;
    *AEVUM_VIDEO_RASTER = 1;
    *AEVUM_PRESENT_CONTROL = 3;
    *AEVUM_PRESENT_ORIGIN = AEVUM_PACK_XY(43, 42);
    *AEVUM_PRESENT_CLIP_ORIGIN = 0;
    *AEVUM_PRESENT_CLIP_SIZE = AEVUM_PACK_XY(1024, 768);
    *AEVUM_PRESENT_KEY = 220;
    *AEVUM_SCENE_COPPER = AEVUM_COPPER_ENABLE;
    *AEVUM_DISPLAY_COPPER = AEVUM_COPPER_ENABLE;
    *AEVUM_RASTER_BUFFER_CONTROL = AEVUM_BUFFER_1024;
    *AEVUM_GLYPH_CONTROL = 1;
    AEVUM_GLYPH_MAP[5] = GLYPH_CELL;
}

static void exit_graphics(void)
{
    use_graphics();
    /* Acquiring twice must preserve the original settings, even after writes. */
    TaskExit(GraphicsAcquire() == 0 ? 23 : 90);
}

bool test_graphics_exit(void)
{
    prepare_console();
    int32_t id = TaskSpawnFn(&exit_graphics, "gfxexit", TASK_BACKGROUND, 1);
    /* The plane is disabled for the next owner, and the map keeps its bytes (ADR 0030 §5). */
    return id > 0 && TaskWait(id) == 23 && console_restored() && AEVUM_GLYPH_MAP[5] == GLYPH_CELL;
}

static void fill_and_sleep(void)
{
    use_graphics();
    while ((*AEVUM_RASTER_BUFFER_STATUS & AEVUM_BUFFER_1024) == 0) {
    }
    *AEVUM_BLIT_DST = (uint32_t)AEVUM_HIRES_FRAMEBUFFER;
    *AEVUM_BLIT_DST_XY = 0;
    *AEVUM_BLIT_DST_STRIDE = 0;
    *AEVUM_BLIT_SIZE = AEVUM_PACK_XY(1024, 768);
    *AEVUM_BLIT_COLOR = 0x21;
    *AEVUM_BLIT_START = AEVUM_BLIT_FILL;
    *AEVUM_RASTER_FLIP = AEVUM_BUFFER_1024;
    owner_started = true;
    TaskSleep(1000);
}

static bool wait_for_owner(void)
{
    for (uint32_t poll = 0; poll < 6 && !owner_started; poll++) {
        TaskSleep(10);
    }
    return owner_started;
}

bool test_graphics_kill(void)
{
    prepare_console();
    owner_started = false;
    uint32_t flips = *AEVUM_RASTER_FLIPS_1024;
    int32_t id = TaskSpawnFn(&fill_and_sleep, "gfxkill", TASK_BACKGROUND, 1);
    if (id <= 0) {
        return false;
    }
    bool started = wait_for_owner();
    uint32_t pending = AEVUM_BUFFER_PENDING(AEVUM_BUFFER_1024);
    bool ok = started && (*AEVUM_RASTER_BUFFER_STATUS & pending) != 0 &&
              *AEVUM_BLIT_EDGES == HIRES_FILL_EDGES && *AEVUM_BLIT_REMAINING > 0 &&
              GraphicsAcquire() == KERR_BUSY;
    bool killed = TaskKill(id) == 0;
    ok = ok && killed && TaskWait(id) == -1 && console_restored() &&
         (*AEVUM_RASTER_BUFFER_STATUS & pending) == 0 && *AEVUM_BLIT_REMAINING > 0;
    /* The full page takes about 50 ms. Give the admitted blit time to retire. */
    TaskSleep(60);
    return ok && (*AEVUM_RASTER_BUFFER_STATUS & AEVUM_BUFFER_1024) == 0 &&
           *AEVUM_RASTER_FLIPS_1024 == flips && *AEVUM_BLIT_REMAINING == 0;
}

static void trap_graphics(void)
{
    use_graphics();
    trapped = *(const volatile uint32_t *)0x01000000u;
}

bool test_graphics_trap(void)
{
    prepare_console();
    uint32_t sequence = kernel_crash_record[0];
    int32_t id = TaskSpawnFn(&trap_graphics, "gfxtrap", TASK_BACKGROUND, 1);
    return id > 0 && TaskWait(id) == -1 && console_restored() &&
           kernel_crash_record[0] == sequence + 1 && kernel_crash_record[6] == 12;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
