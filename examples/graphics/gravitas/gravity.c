// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gravitas.h"
#include <cons32_g2_driver.h>
#include <cons32_gfx2.h>
#include <cons32_pp.h>

CoreView state_view[2];
bool numeric_tex;
static CoreResource state[2];
static CoreView target[2], bins, forces;
static CoreBinding gravity, quantize[2], advance[2], snapshot[2];
static uint32_t words[2 * N], result[2 * N];
static bool on_cpu;
static Body saved_wells[3];

static Cons32DeviceStatus surface(uint32_t width, uint32_t rows, CoreResource *res,
                                  CoreView *out, CoreView *in)
{
    CoreSurface s = {0, width, rows, width, 8, CORE_VRAM, 0, 0};
    TRY(core_alloc(ctx, CORE_VRAM, width * rows, 0, res));
    TRY(core_view(ctx, *res, &s, out));
    s.space = CORE_INPUT;
    s.flags = CORE_MANAGED;
    return core_view(ctx, *res, &s, in);
}

static Cons32DeviceStatus copy_kernel(CoreProgram *code)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(1, 0), 0);
    pp_result(&p, 1);
    TRY(pp_end(&p));
    return core_program(ctx, CORE_PP_V1, p.words, p.pairs, code);
}

Cons32DeviceStatus gravity_init(void)
{
    CoreProgram force, project, drift, copy;
    CoreResource grid, output, field;
    CoreView xy, fx, lut, x, y;
    numeric_tex = numeric_tex && g2_driver_pp_check(CONS32_GFX2_CAP_NUMERIC_TEX) == CONS32_DEVICE_OK;
    if (numeric_tex) {
        Print("GRAVITAS native TEX enabled\n");
    }
    TRY(force_kernel(&force));
    TRY(project_kernel(&project, true));
    TRY(drift_kernel(&drift));
    TRY(copy_kernel(&copy));
    TRY(surface(2 * N, 1, &grid, &bins, &xy));
    TRY(surface(4 * N, 1, &output, &forces, &fx));
    CoreSurface image = {0, 256, 256, 256, 8, CORE_INPUT, CORE_MANAGED, 0};
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(art.field), 0, &field));
    TRY(core_upload(ctx, field, 0, art.field, sizeof(art.field), NULL));
    TRY(core_view(ctx, field, &image, &lut));
    CoreRect a = {0, 0, N, 1};
    CoreRect b = {N, 0, N, 1};
    TRY(core_subview(ctx, xy, a, &x));
    TRY(core_subview(ctx, xy, b, &y));
    TRY(core_bind(ctx, force, &gravity));
    TRY(core_bind_surface(ctx, gravity, 0, x));
    TRY(core_bind_surface(ctx, gravity, 1, y));
    TRY(core_bind_surface(ctx, gravity, 2, lut));
    for (uint32_t i = 0; i < 2; i++) {
        TRY(surface(4 * N, 2, &state[i], &target[i], &state_view[i]));
        TRY(core_bind(ctx, project, &quantize[i]));
        TRY(core_bind_surface(ctx, quantize[i], 0, state_view[i]));
        TRY(core_bind(ctx, copy, &snapshot[i]));
        TRY(core_bind_surface(ctx, snapshot[i], 0, state_view[i]));
        TRY(core_bind(ctx, drift, &advance[i]));
        TRY(core_bind_surface(ctx, advance[i], 0, state_view[i]));
        TRY(core_bind_surface(ctx, advance[i], 1, fx));
        TRY(core_bind_surface(ctx, advance[i], 2, xy));
        TRY(core_bind_surface(ctx, advance[i], 3, lut));
    }
    return CONS32_DEVICE_OK;
}

static void pack(void)
{
    for (uint32_t i = 0; i < N; i++) {
        words[i] = bodies[i].x | ((uint32_t)bodies[i].vx << 18);
        words[i + N] = bodies[i].y | ((uint32_t)bodies[i].vy << 18);
    }
}

/* Switching to CPU is the only interactive operation needing a snapshot. */
static Cons32DeviceStatus recover(uint32_t bank)
{
    CoreFrame f;
    TRY(core_begin(ctx, &f));
    TRY(core_compute(&f, target[1 - bank], snapshot[bank], 8));
    TRY(core_readback(&f, 0, sizeof(words), words));
    for (uint32_t i = 0; i < N; i++) {
        bodies[i].x = words[i] & 262143;
        bodies[i].y = words[i + N] & 262143;
        bodies[i].vx = (int32_t)words[i] >> 18;
        bodies[i].vy = (int32_t)words[i + N] >> 18;
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus configure(CoreBinding binding)
{
    uint32_t mass = sim.scene == CHAOS ? 64 : sim.scene == DISC ? 112 : 200;
    for (uint32_t k = 0; k < 3; k++) {
        TRY(core_bind_uniform(ctx, binding, 3 * k, wells[k].x / (5 * SCALE)));
        TRY(core_bind_uniform(ctx, binding, 3 * k + 1, wells[k].y / (5 * SCALE)));
        TRY(core_bind_uniform(ctx, binding, 3 * k + 2, k < well_count ? mass : 0));
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus prepare(void)
{
    uint32_t bank = sim.tick & 1;
    if (sim.scalar && !on_cpu && sim.tick) {
        TRY(recover(bank));
    }
    on_cpu = sim.scalar;
    if (sim.scalar && !sim.paused) {
        cpu_step();
        bank ^= 1;
    }
    if (!sim.tick || (sim.scalar && !sim.paused)) {
        pack();
        TRY(core_upload(ctx, state[bank], 0, (uint8_t *)words, sizeof(words), NULL));
    }
    if (!sim.scalar && !sim.paused) {
        TRY(configure(advance[bank]));
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus solve(CoreFrame *frame, uint32_t bank)
{
    TRY(core_compute(frame, bins, quantize[bank], 8));
    return core_compute(frame, forces, gravity, 32);
}

Cons32DeviceStatus record_step(CoreFrame *frame, uint32_t *bank)
{
    *bank = sim.tick & 1;
    if (!sim.paused) {
        if (!sim.scalar) {
            TRY(solve(frame, *bank));
            TRY(core_compute(frame, target[1 - *bank], advance[*bank], 32));
        }
        *bank ^= 1;
        move_wells();
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus compare(uint32_t *expected, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        if (result[i] != expected[i]) {
            Print("Mismatch scene %u tick %u word %u PP %x CPU %x\n",
                  sim.scene + 1, sim.tick, i, result[i], expected[i]);
            return CONS32_DEVICE_IO;
        }
    }
    return CONS32_DEVICE_OK;
}

/* Diagnostic jobs only. The next pass consumes VRAM even when we download
 * a copy for comparison. Never feed the reference back after step zero. */
Cons32DeviceStatus verify_step(void)
{
    CoreFrame frame;
    uint32_t bank = sim.tick & 1;
    TRY(prepare());
    cpu_step();
    TRY(core_begin(ctx, &frame));
    TRY(solve(&frame, bank));
    TRY(core_readback(&frame, 0, sizeof(reference), result));
    g2_driver_compute_times(&sim.job, &sim.download);
    TRY(compare(reference, N));
    TRY(core_begin(ctx, &frame));
    TRY(core_compute(&frame, target[1 - bank], advance[bank], 32));
    TRY(core_readback(&frame, 0, sizeof(result), result));
    uint32_t read;
    g2_driver_compute_times(&sim.integrate, &read);
    sim.pp = sim.job + sim.integrate;
    pack();
    TRY(compare(words, 2 * N));
    move_wells();
    for (uint32_t k = 0; k < well_count; k++) {
        saved_wells[k] = wells[k];
    }
    return CONS32_DEVICE_OK;
}

/* The rendered frames ran with no intermediate reads. Advance the CPU
 * independently from its last verified state and inspect only the final bank. */
Cons32DeviceStatus check_resident(void)
{
    uint32_t end = sim.tick;
    for (uint32_t k = 0; k < well_count; k++) {
        wells[k] = saved_wells[k];
    }
    sim.tick -= 5;
    while (sim.tick < end) {
        cpu_step();
        move_wells();
    }
    pack();
    CoreFrame f;
    uint32_t bank = end & 1;
    TRY(core_begin(ctx, &f));
    TRY(core_compute(&f, target[1 - bank], snapshot[bank], 8));
    TRY(core_readback(&f, 0, sizeof(result), result));
    return compare(words, 2 * N);
}
