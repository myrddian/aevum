// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gravitas.h"
#include <string.h>

Body bodies[N], wells[3];
uint32_t well_count;
uint32_t reference[N];
static uint8_t pos[2 * N];

void reset_scene(uint32_t scene)
{
    sim.scene = scene;
    sim.tick = 0;
    sim.frame = 0;
    sim.energy = 0;
    sim.build = 0;
    sim.send = 0;
    sim.wait = 0;
    sim.cpu = 0;
    sim.pp = 0;
    sim.job = 0;
    sim.download = 0;
    sim.integrate = 0;
    sim.paused = false;
    memcpy(bodies, art.initial[scene], sizeof(bodies));
    well_count = scene == CHAOS ? 3 : (scene == DISC || scene == SINGULARITY ? 1 : 0);
    wells[0] = (Body){320 * SCALE, 240 * SCALE, 0, 0};
    if (scene == CHAOS) {
        wells[0] = (Body){320 * SCALE, 143 * SCALE, 980, 30};
        wells[1] = (Body){417 * SCALE, 298 * SCALE, -490, 870};
        wells[2] = (Body){223 * SCALE, 298 * SCALE, -490, -900};
    }
}

static void scalar(void)
{
    for (uint32_t i = 0; i < N; i++) {
        int32_t fx = -128 * N, fy = -128 * N;
        for (uint32_t j = 0; j < N; j++) {
            uint32_t x = 128 + pos[j] - pos[i];
            uint32_t y = 128 + pos[N + j] - pos[N + i];
            fx += art.field[y * 256 + x];
            fy += art.field[x * 256 + y];
        }
        reference[i] = ((uint32_t)fy << 16) | ((uint32_t)fx & 65535);
    }
}

/* Kick then drift in Q8 pixel coordinates. A damped wall returns escaping
 * stars to the viewing window. Saturation bounds the next LUT index. */
static void drift(int32_t *p, int32_t *v, int32_t force, int32_t lo, int32_t hi)
{
    int32_t speed = *v + force / 24;
    if (speed > 3200) {
        speed = 3200;
    } else if (speed < -3200) {
        speed = -3200;
    }
    *p += speed;
    if (*p < lo * SCALE || *p > hi * SCALE) {
        *p = (*p < lo * SCALE ? lo : hi) * SCALE;
        speed = -speed * 3 / 4;
    }
    *v = speed;
}

static void attract(int32_t x, int32_t y, int32_t *fx, int32_t *fy)
{
    int32_t mass = sim.scene == CHAOS ? 64 : sim.scene == DISC ? 112 : 200;
    for (uint32_t k = 0; k < well_count; k++) {
        int32_t dx = 128 + wells[k].x / (5 * SCALE) - x;
        int32_t dy = 128 + wells[k].y / (5 * SCALE) - y;
        *fx += mass * (art.field[dy * 256 + dx] - 128);
        *fy += mass * (art.field[dx * 256 + dy] - 128);
    }
}

static void integrate(const uint32_t *result)
{
    uint32_t energy = 0;
    for (uint32_t i = 0; i < N; i++) {
        Body *b = &bodies[i];
        int32_t fx = (int32_t)(result[i] << 16) >> 16;
        int32_t fy = (int32_t)result[i] >> 16;
        attract(pos[i], pos[i + N], &fx, &fy);
        drift(&b->x, &b->vx, fx, 22, 617);
        drift(&b->y, &b->vy, fy, 77, 402);
        energy += (b->vx * b->vx + b->vy * b->vy) >> 10;
    }
    sim.energy = energy / N;
}

void move_wells(void)
{
    if (sim.scene == CHAOS) {
        int32_t ax[3], ay[3];
        for (uint32_t i = 0; i < 3; i++) {
            ax[i] = 0;
            ay[i] = 0;
            attract(wells[i].x / (5 * SCALE), wells[i].y / (5 * SCALE), &ax[i], &ay[i]);
        }
        for (uint32_t i = 0; i < 3; i++) {
            Body *w = &wells[i];
            drift(&w->x, &w->vx, ax[i], 64, 576);
            drift(&w->y, &w->vy, ay[i], 109, 370);
        }
    }
    sim.tick++;
}

void cpu_step(void)
{
    for (uint32_t i = 0; i < N; i++) {
        pos[i] = bodies[i].x / (5 * SCALE);
        pos[N + i] = bodies[i].y / (5 * SCALE);
    }
    uint32_t start = TimeEdges();
    scalar();
    integrate(reference);
    sim.cpu = TimeEdges() - start;
}
