// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gravitas.h"
#include <string.h>

CoreContext ctx;
Atlas art;
State sim;

static int32_t bound(int32_t v, int32_t low, int32_t high)
{
    return v < low ? low : v > high ? high : v;
}

static void pointer(uint32_t kind, uint32_t event)
{
    Body *w = &wells[0];
    int x = w->x >> 8, y = w->y >> 8;
    if (kind == 2) {
        x = event & 1023;
        y = (event >> 10) & 1023;
    } else if (kind == 1 && (event & 65536)) {
        int key = event & 65535;
        x += key == 79 ? 16 : key == 80 ? -16 : 0;
        y += key == 81 ? 16 : key == 82 ? -16 : 0;
    }
    w->x = bound(x, 48, 591) * SCALE;
    w->y = bound(y, 110, 370) * SCALE;
}

static bool quit(void)
{
    while (EventAvail()) {
        uint32_t e = GetEvent();
        uint32_t kind = e >> 24;
        uint32_t ch = e & 65535;
        if (kind == 1 && (e & 65536)) {
            if (ch == 41) {
                return true;
            }
            if (ch == 58) {
                sim.stats = !sim.stats;
            }
        }
        if (sim.scene == SINGULARITY) {
            pointer(kind, e);
        }
        if (kind != 7) {
            continue;
        }
        if (ch == 'q' || ch == 'Q' || ch == 3) {
            return true;
        }
        if (ch >= '1' && ch <= '5') {
            reset_scene(ch - '1');
        } else if (ch == 'r' || ch == 'R') {
            reset_scene(sim.scene);
        } else if (ch == ' ') {
            sim.paused = !sim.paused;
        } else if (ch == 'm' || ch == 'M') {
            sim.mute = !sim.mute;
        } else if (ch == 'c' || ch == 'C') {
            sim.scalar = !sim.scalar;
            sim.stats = true;
        } else if (ch == 'b' || ch == 'B') {
            sim.stats = !sim.stats;
        }
    }
    return false;
}

static void report(void)
{
    Print("GRAVITAS %u step %u PP %u us CPU %u us\n", sim.scene + 1, sim.tick,
          sim.pp / 16, sim.cpu / 16);
    Print("Job %u us read %u us integrate %u us frame %u us\n",
          sim.job / 16, sim.download / 16, sim.integrate / 16, sim.frame / 16);
}

static Cons32DeviceStatus play(bool bench)
{
    TRY(gravity_init());
    TRY(sky_init());
    reset_scene(COLLISION);
    music_init();
    if (bench) {
        for (uint32_t scene = 0; scene < SCENES; scene++) {
            reset_scene(scene);
            for (uint32_t n = 0; n < 3; n++) {
                TRY(verify_step());
            }
            uint32_t start = TimeEdges();
            for (uint32_t n = 0; n < 5; n++) {
                music_update();
                TRY(present());
            }
            sim.frame = (TimeEdges() - start) / 5;
            report();
            TRY(check_resident());
        }
        Print("GRAVITAS %u force vectors and states matched\n", N * SCENES * 3);
        Print("GRAVITAS %u resident states matched\n", N * SCENES);
        return CONS32_DEVICE_OK;
    }
    uint32_t start = TimeEdges();
    while (!quit()) {
        music_update();
        TRY(present());
        uint32_t finish = TimeEdges();
        sim.frame = finish - start;
        start = finish;
    }
    Print("GRAVITAS %u step %u frame %u us\n", sim.scene + 1, sim.tick, sim.frame / 16);
    return CONS32_DEVICE_OK;
}

int main(int argc, char **argv)
{
    if (FileRead("/DEMO/GRAV.DAT", (uint8_t *)&art, sizeof(art)) != sizeof(art)) {
        Print("Missing GRAV.DAT\n");
        return 1;
    }
    Cons32DeviceStatus status = core_open(CORE_640, 0, &ctx);
    if (!status) {
        ConPointer(1, 1);
        numeric_tex = argc > 1 && !strcmp(argv[1], "wide");
        status = play(numeric_tex || (argc > 1 && !strcmp(argv[1], "bench")));
        music_stop();
        ConPointer(1, 0);
        Cons32DeviceStatus closed = core_close(ctx);
        if (!status) {
            status = closed;
        }
    }
    if (status) {
        Print("GRAVITAS failed %d at step %u\n", status, sim.tick);
        return 1;
    }
    return 0;
}
