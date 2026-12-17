// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

/* Link the actual guest program generators. Replace only the registration
 * endpoint so the exact instruction words enter the replay descriptors. */
#include "gfx2_draw_test.h"
#include "../../../examples/graphics/gravitas/gravitas.h"
#include <stdio.h>

CoreContext ctx;
bool numeric_tex;
static DrawSet *descriptors;
static uint32_t first_free;

Cons32DeviceStatus core_program(CoreContext context, uint32_t isa, const uint32_t *words,
                                uint32_t pairs, CoreProgram *out)
{
    assert(context == ctx && isa == CORE_PP_V1);
    uint32_t slot = first_free;
    first_free += (pairs + 7) / 8;
    assert(first_free <= 56);
    draw_set_program(descriptors, slot, words, pairs);
    *out = 0x11000000u | ((pairs - 1) << 8) | slot;
    fprintf(stderr, "GRAVITAS slot=%u pairs=%u\n", slot, pairs);
    return CONS32_DEVICE_OK;
}

static void initial_state(uint8_t *vram, const char *path)
{
    static Atlas atlas;
    FILE *input = fopen(path, "rb");
    assert(input && fread(&atlas, sizeof atlas, 1, input) == 1);
    fclose(input);
    for (unsigned i = 0; i < N; i++) {
        const uint8_t *body = (const uint8_t *)&atlas.initial[GENESIS][i];
        le_write(vram + 2048 + 4 * i, le_read(body) | (le_read(body + 8) << 18));
        le_write(vram + 2560 + 4 * i, le_read(body + 4) | (le_read(body + 12) << 18));
    }
    memcpy(vram + 4096, atlas.field, sizeof atlas.field);
}

void gravitas_replay(DrawSet *set, uint8_t *state, const char *path, bool native)
{
    descriptors = set;
    numeric_tex = native;
    first_free = 32;
    draw_set_reset(set);
    initial_state(gfx2_vram(state) + TARGET_BASE, path);
    CoreProgram project, force, drift;
    assert(!project_kernel(&project, true));
    assert(!force_kernel(&force));
    assert(!drift_kernel(&drift));
    uint32_t managed = 0x80000213;
    draw_set_surface(set, 1, TARGET_BASE, SIZE(256, 1), 256, SURFACE_VRAM);
    draw_set_surface(set, 2, TARGET_BASE + 256, SIZE(512, 1), 512, SURFACE_VRAM);
    draw_set_surface(set, 3, TARGET_BASE + 768, SIZE(512, 2), 512, SURFACE_VRAM);
    draw_set_surface(set, 4, TARGET_BASE + 2048, SIZE(512, 2), 512, managed);
    draw_set_surface(set, 5, TARGET_BASE, SIZE(128, 1), 256, managed);
    draw_set_surface(set, 6, TARGET_BASE + 128, SIZE(128, 1), 256, managed);
    draw_set_surface(set, 7, TARGET_BASE + 4096, SIZE(256, 256), 256, managed);
    draw_set_surface(set, 8, TARGET_BASE + 256, SIZE(512, 1), 512, managed);
    draw_set_surface(set, 9, TARGET_BASE, SIZE(256, 1), 256, managed);
    const uint32_t list[] = {
        SURF(0, 4), project, 0x22010021, 1, DRAW, 0, SIZE(256, 1), ENDB, FENCE,
        SURF(0, 5), SURF(1, 6), SURF(2, 7), force, 0x22010062, 1, DRAW, 0, SIZE(128, 1), ENDB, FENCE,
        SURF(0, 4), SURF(1, 8), SURF(2, 9), SURF(3, 7), drift,
        0x12010000, 64, 0x12010001, 48, 0x22010063, 2, DRAW, 0, SIZE(128, 2), ENDB, FENCE, 0};
    draw_set_list(set, list, sizeof list / sizeof list[0]);
}
