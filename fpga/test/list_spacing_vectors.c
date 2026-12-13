// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "list_internal.h"
#include <assert.h>
#include <stdio.h>

static void reserve(ListEngine *engine, const ListDeviceView *view, unsigned sample, uint32_t target)
{
    ListChannel *job = &engine->channels[0];
    *job = (ListChannel){
        .config.authority = 0x101, .wait_mode = 5+sample, .wait_operand = target,
        .adjacent = {0x1005b414, 100}, .generation = 1
    };
    list_timing_arm(engine, 0, view);
}

static void check(ListDeviceView now, unsigned old_mode, unsigned new_mode, int spacing)
{
    ListEngine engine = {0};
    uint32_t first_sample = now.sample+4;
    uint32_t phase = now.sound_phase / 100u;  /* RTL stores the phase in 100 Hz units. */
    uint32_t due = (4*160000u-phase+440u)/441u-12u;
    uint32_t first = old_mode ? first_sample : (uint32_t)now.clocks+due;
    reserve(&engine, &now, old_mode, first);
    assert(engine.timed_channel == 1);
    engine.timed_channel = 0;  /* Cancellation retains the earliest next service edge. */
    uint32_t target = new_mode ? first_sample+spacing : (uint32_t)now.clocks+due+spacing;
    reserve(&engine, &now, new_mode, target);
    assert(engine.timed_channel == 1 || engine.channels[0].error == LIST_OVERLAP);
    printf("%x %x %x %x %x %x %x %x\n", (uint32_t)now.clocks, now.sample, phase,
           first, target, old_mode, new_mode, engine.timed_channel == 0);
}

int main(void)
{
    for (unsigned p = 0; p < 160000; p += 313) {
        ListDeviceView now = {.clocks = UINT64_C(0xffffff00), .sample = UINT32_MAX-2, .sound_phase = p*100u};
        for (unsigned old = 0; old < 2; old++) {
            for (unsigned next = 0; next < 2; next++) {
                for (int space = -2; space <= 18; space++) check(now, old, next, space);
            }
        }
    }
    return ferror(stdout);
}
