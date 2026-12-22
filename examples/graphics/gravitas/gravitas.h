// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GRAVITAS_H
#define GRAVITAS_H

#include <aevum.h>
#include <aevum_gfxcore.h>
#include <kernel.h>
#include <stdbool.h>

#define N 128
#define SCALE 256
#define HEIGHT 800
#define TRY(call) do { AevumDeviceStatus err = (call); if (err) return err; } while (0)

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

AevumDeviceStatus gravity_init(void);
extern bool numeric_tex;
void reset_scene(uint32_t scene);
extern uint32_t reference[N];
extern CoreView state_view[2];

void cpu_step(void);
void move_wells(void);
AevumDeviceStatus force_kernel(CoreProgram *code);
AevumDeviceStatus project_kernel(CoreProgram *code, bool bins);
AevumDeviceStatus drift_kernel(CoreProgram *code);
AevumDeviceStatus verify_step(void);
AevumDeviceStatus check_resident(void);
AevumDeviceStatus prepare(void);
AevumDeviceStatus record_step(CoreFrame *frame, uint32_t *bank);
AevumDeviceStatus lights_init(void);
AevumDeviceStatus lights(CoreFrame *frame, uint32_t bank, CoreView back);
AevumDeviceStatus sky_init(void);
AevumDeviceStatus present(void);
void music_init(void);
void music_update(void);
void music_stop(void);

#endif
