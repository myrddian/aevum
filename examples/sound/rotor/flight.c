// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rotor.h"

/* The helicopter: two rotor loops that spin up, fly past at each new part and
 * leave. A bar is 32 ticks. The right loop runs half a blade behind the left. */
#define BAR 32
#define HALF_BLADE 1102u

static void launch(void)
{
    pcm_loop(V_ROTOR_LEFT, ROTOR, 0, 0);
    pcm_loop(V_ROTOR_RIGHT, ROTOR, HALF_BLADE, 0);
}

static int limit(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

static void place(int rate, int volume, int centre)
{
    volume = limit(volume, 0, 255);
    pcm_shape(V_ROTOR_LEFT, rate, volume, limit(centre - 85, 0, 255));
    pcm_shape(V_ROTOR_RIGHT, rate, volume, limit(centre + 85, 0, 255));
}

/* The turbine climbs two octaves through the build and circles faster as it goes. */
static void riser(int tick)
{
    int age = tick - 38 * BAR;

    if (age < 0 || age >= 2 * BAR) {
        return;
    }
    if (age == 0) {
        pcm_loop(V_CRASH, RISER, 0, AEVUM_COMPACT_PING_PONG);
    }
    int turn = (age * (8 + age / 4)) & 255;
    int pan = turn < 128 ? turn * 2 : 511 - turn * 2;
    pcm_shape(V_CRASH, 0x4000 + age * age * 12, 20 + age * 7 / 2, pan);
}

void flight_tick(int tick)
{
    static const uint8_t hover[PARTS] = {92, 46, 36, 66, 34, 34, 74, 38, 34, 50};
    int bar = tick / BAR, part = section(bar);
    int level = hover[part], away = tick - LAST_HIT * BAR;

    if (tick == 0 || tick == 2 * BAR) {
        launch(); /* the second start puts the blades back on the beat */
    }
    riser(tick);
    if (tick < 2 * BAR) {
        place(0x2400 + tick * 368, 12 + tick * 5 / 4, 128);
        return;
    }
    if (away >= 0) {
        place(0x8000 - away * 90, 110 - away * 3 / 2, 128 + away * 2);
        return;
    }
    /* Doppler: high while it approaches, low once past. The bends cancel over
     * the bar, so the blades stay on the sixteenths. */
    if (bar % 4 == 0 && bar >= 4) {
        int x = tick % BAR - BAR / 2, distance = x < 0 ? -x : x;
        int side = bar & 4 ? x : -x;
        place(0x8000 - x * 130, level + 78 - distance * 5, 128 + side * 7);
        return;
    }
    place(NATURAL_RATE, level, 128);
}
