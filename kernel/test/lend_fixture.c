/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "lend_fixture.h"

#include "../gfx_device.h"
#include "../graphics_lend.h"
#include "../input.h"

#define KEY_PRESS 0x01010000u /* a key event, pressed, scancode in bits 15:0 */
#define KEY_RELEASE 0x01000000u
#define SCANCODE_LCTRL 224u
#define SCANCODE_LALT 226u
#define SCANCODE_F12 69u

int32_t lend_fx_own_console(void)
{
    int32_t id = ConCreate(0, 0);

    if (id <= VCON_SYSTEM) {
        return id;
    }
    kernel_lock();
    sched_current()->vcon = vcon_get(id);
    input_set_foreground(id, TaskId());
    kernel_unlock();
    return id;
}

int32_t lend_fx_spawn_on_console(void (*fn)(void), const char *name, int32_t priority)
{
    int32_t console = ConCreate(0, 0);
    int32_t id;

    if (console <= VCON_SYSTEM) {
        return console;
    }
    ConChildren(console);
    id = TaskSpawnFn(fn, name, priority, 1);
    ConChildren(0);
    return id;
}

uint32_t lend_fx_event(uint32_t ms)
{
    for (uint32_t waited = 0; waited <= ms; waited += 10) {
        while (EventAvail()) {
            uint32_t event = (uint32_t)GetEvent();

            if ((event >> INPUT_EVENT_TYPE_SHIFT) == INPUT_EVENT_GRAPHICS) {
                return event;
            }
        }
        TaskSleep(10);
    }
    return 0;
}

void lend_fx_console_key(uint32_t scancode)
{
    kernel_lock();
    input_queue_put(KEY_PRESS | SCANCODE_LCTRL);
    input_queue_put(KEY_PRESS | SCANCODE_LALT);
    input_queue_put(KEY_PRESS | scancode);
    input_queue_put(KEY_RELEASE | scancode);
    input_queue_put(KEY_RELEASE | SCANCODE_LALT);
    input_queue_put(KEY_RELEASE | SCANCODE_LCTRL);
    kernel_unlock();
}

bool lend_fx_wait(volatile int32_t *flag, uint32_t ms)
{
    for (uint32_t waited = 0; waited < ms && *flag == 0; waited += 10) {
        TaskSleep(10);
    }
    return *flag != 0;
}

void lend_fx_console_display(void)
{
    *AEVUM_MODE = 1;
    *AEVUM_VIDEO_RASTER = 0;
}

/* Leaves the graphics device quiet and shows the system console for the next test. */
void lend_fx_tidy(void)
{
    gfx_device_release();
    gfx_device_settle_on();
    ConShow(VCON_SYSTEM);
}

void lend_fx_acquire_exit(void)
{
    TaskExit(GraphicsAcquire());
}

/* Runs fn as a lender task, at interactive priority, from the console's display to its end. */
void lend_fx_run(void (*fn)(void))
{
    int32_t id;

    lend_fx_console_display();
    id = TaskSpawnFn(fn, "lender", TASK_INTERACTIVE, 1);
    if (id > 0) {
        TaskWait(id);
    }
    lend_fx_tidy();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
