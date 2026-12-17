// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GRAVITAS_H
#define GRAVITAS_H

#include <cons32.h>
#include <cons32_gfxcore.h>
#include <kernel.h>
#include <stdbool.h>

#define N 128
#define SCALE 256
#define HEIGHT 800
#define TRY(call) do { Cons32DeviceStatus err = (call); if (err) return err; } while (0)

enum { GENESIS, DISC, COLLISION, SINGULARITY, CHAOS, SCENES };
typedef struct {
    int32_t x, y, vx, vy;
} Body;

typedef struct {
    uint32_t palette[256], gradient[360];
    uint8_t field[65536];
    Body initial[SCENES][N];
    uint8_t tiles[32768];
    uint8_t pixels[640 * HEIGHT];
} Atlas;

typedef struct {
    uint32_t job, download, pp, cpu, integrate, frame, tick, energy;
    uint32_t scene, build, send, wait;
    bool paused, stats, mute, scalar;
} State;

extern CoreContext ctx;
extern Atlas art;
extern State sim;
extern Body bodies[N];
extern Body wells[3];
extern uint32_t well_count;

Cons32DeviceStatus gravity_init(void);
extern bool numeric_tex;
void reset_scene(uint32_t scene);
extern uint32_t reference[N];
extern CoreView state_view[2];

void cpu_step(void);
void move_wells(void);
Cons32DeviceStatus force_kernel(CoreProgram *code);
Cons32DeviceStatus project_kernel(CoreProgram *code, bool bins);
Cons32DeviceStatus drift_kernel(CoreProgram *code);
Cons32DeviceStatus verify_step(void);
Cons32DeviceStatus check_resident(void);
Cons32DeviceStatus prepare(void);
Cons32DeviceStatus record_step(CoreFrame *frame, uint32_t *bank);
Cons32DeviceStatus lights_init(void);
Cons32DeviceStatus lights(CoreFrame *frame, uint32_t bank, CoreView back);
Cons32DeviceStatus sky_init(void);
Cons32DeviceStatus present(void);
void music_init(void);
void music_update(void);
void music_stop(void);

#endif
