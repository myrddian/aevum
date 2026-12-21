// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

/* Replay the Chrome and Velvet instruction sequences from AFTERGLOW effects.c
 * on the guest atlas and synthetic textures in the C device and RTL. */
#include "gfx2_products.h"
#include "gfx2_profile.h"
#include "cons32_machine.h"
#include "video_list_tick.h"
#include "../../../examples/graphics/afterglow/optics.h"
#include <stdio.h>
#include <stdlib.h>

void gravitas_replay(DrawSet *set, uint8_t *state, const char *path, bool native);

static void synthetic(DrawSet *set, uint8_t *state, bool velvet, unsigned gap)
{
    PPProgram p;
    draw_set_reset(set);
    draw_set_surface(set, 1, TARGET_BASE, SIZE(640, 480), 640, SURFACE_VRAM);
    for (unsigned i = 0; i < 5 * 65536; i++) {
        uint8_t value = (uint8_t)(17 * i + 3 * (i >> 8) + 29 * (i >> 16));
        gfx2_vram(state)[0x400000 + i + (i >> 16) * gap] = value;
    }
    for (unsigned i = 0; i < 5; i++) {
        draw_set_surface(set, 2 + i, 0x400000 + (i << 16) + i * gap,
                         SIZE(256, 256), 256, 0x80000313);
    }
    if (velvet) {
        pp_begin(&p);
        pp_emit(&p, pp_tex_aff(0, 0), pp_alu_i(PP_REMAP, 0, 0, 0));
        pp_emit(&p, 0, pp_out(0));
        assert(pp_end(&p) == CONS32_DEVICE_OK);
    } else {
        optical_program(&p, LOGO_U, true);
        assert(pp_end(&p) == CONS32_DEVICE_OK);
    }
    draw_set_program(set, 33, p.words, p.pairs);
    for (unsigned i = 0; i < 256; i++) {
        set->slot[40 + i / 64][i / 4 % 16] |= (3u + i % 32 / 5) << (8 * (i % 4));
    }
    const uint32_t list[] = {
        SURF(0, 2), SURF(1, 3), SURF(2, 4), SURF(3, 5), SURF(4, 6),
        0x12010000, 7, 0x12010001, 13, 0x12010002, 93,
        0x12010012, 63361, 0x12010013, 1913, 0x12010014, 1045, 0x12010015, 66179,
        0x15000028, BANDS1, 48, PROG_BACKDROP, DRAW, 0, SIZE(640, 480),
        0x11000021 | ((p.pairs - 1) << 8), DRAW, 0, SIZE(640, 480), ENDB, 0};
    draw_set_list(set, list, sizeof(list) / 4);
}

/* Use the same five fields and 2x banner transform as the guest title.
 * Compare a fixed animation instant against the C device on every build. */
static void title(DrawSet *set, uint8_t *state, const char *path, bool dissolve, uint32_t threshold)
{
    static Atlas atlas;
    FILE *input = fopen(path, "rb");
    assert(input && fread(&atlas, sizeof(atlas), 1, input) == 1);
    fclose(input);
    const unsigned fields[] = {LOGO_U, LOGO_V, CHROME, LETTERS, WAVES};
    draw_set_reset(set);
    draw_set_surface(set, 1, TARGET_BASE, SIZE(640, 480), 640, SURFACE_VRAM);
    for (unsigned i = 0; i < 5; i++) {
        const Field *f = &atlas.view[fields[i]];
        uint32_t w = le_read((const uint8_t *)&f->width);
        uint32_t h = le_read((const uint8_t *)&f->height);
        uint32_t offset = le_read((const uint8_t *)&f->offset);
        assert(offset < sizeof(atlas.pixels) && h && w <= (sizeof(atlas.pixels) - offset) / h);
        draw_set_surface(set, 2 + i, 0x400000 + offset, SIZE(w, h), w, 0x80000313);
    }
    memcpy(gfx2_vram(state) + 0x400000, atlas.pixels, sizeof(atlas.pixels));
    FILE *hex = fopen("atlas.hex", "w");
    assert(hex);
    for (unsigned i = 0; i < sizeof(atlas.pixels); i += 8) {
        fprintf(hex, "%08x%08x\n", le_read(atlas.pixels + i + 4), le_read(atlas.pixels + i));
    }
    fclose(hex);
    PPProgram p;
    optical_program(&p, LOGO_U, dissolve);
    assert(pp_end(&p) == CONS32_DEVICE_OK);
    draw_set_program(set, 33, p.words, p.pairs);
    const uint32_t list[] = {
        SURF(0, 2), SURF(1, 3), SURF(2, 4), SURF(3, 5), SURF(4, 6),
        0x12010000, 240, 0x12010001, 92, 0x12010002, threshold,
        0x12010012, 32768, 0x12010015, 32768, 0x12010016, -32 * 32768, 0x12010017, -185 * 32768,
        BANDS1, 48, PROG_BACKDROP, DRAW, 0, SIZE(640, 480),
        0x11000021 | ((p.pairs - 1) << 8), DRAW, SIZE(32, 185), SIZE(576, 112), ENDB, 0};
    draw_set_list(set, list, sizeof(list) / 4);
}

/* Replace only the consumer of the signed-I4 product surface. Both
 * programs are checked against the same independent integer oracle. */
static void wide_products(DrawSet *set, unsigned type)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit_r(&p, 0, PP_LDX, 0, 0, 0);
    pp_emit_i(&p, 0, PP_SHL, 0, 0, 1);
    if (type >= PP_TEX16S) {
        pp_emit_i(&p, 0, PP_ADD, 0, 0, 1);
    }
    unsigned shift = type == PP_TEX8S ? 8 : type == PP_TEX16 ? 1 : type == PP_TEX16S ? 16 : 24;
    pp_emit_i(&p, pp_numeric(pp_tex_reg(9, 0, 0, 3), type), PP_SHR, 9, 9, shift);
    pp_emit_out(&p, 0, 9);
    assert(pp_end(&p) == CONS32_DEVICE_OK);
    draw_set_program(set, 33, p.words, p.pairs);
    assert(set->list[11] == 0x11000621);
    set->list[11] = 0x11000021 | ((p.pairs - 1) << 8);
}

static uint8_t product_byte(unsigned type, const int *products, unsigned i)
{
    if (type == PP_TEX8S) {
        return products[i] & 128 ? 255 : 0;
    }
    if (type == PP_TEX16S) {
        return i < 255 && (products[i + 1] & 128) ? 255 : 0;
    }
    if (type == PP_TEX32) {
        return i < 254 ? (uint8_t)products[i + 2] : 0;
    }
    return (uint8_t)(products[i] / 2);
}

static void measured_frame(uint8_t *state, bool products, unsigned type)
{
    Gfx2Profile *profile = calloc(1, cons32_gfx_profile_size());
    assert(profile);
    assert(gfx2_write(state, GFX2_PAGE + 0x304, 2) == CONS32_BUS_READY);
    for (unsigned i = 0; i < 40000000 && !gfx2_reg(state, 0x324); i += 10000) {
        for (unsigned j = 0; j < 10000; j++) {
            devices_tick_profile(state, profile);
        }
    }
    Gfx2PpStats *s = gfx2_profile_stats(profile);
    if (products) {
        unsigned pairs = type >= PP_TEX16S ? 640 : type ? 576 : 768;
        assert(s->pairs == pairs && s->lanes == s->pairs * 4);
        assert(s->remaps == 64 && s->fetches == (type ? 128 : 192));
    }
    fprintf(stderr, "C pairs=%llu lanes=%llu fetch=%llu remap=%llu hits=%llu misses=%llu fills=%llu bytes=%llu\n",
            (unsigned long long)s->pairs, (unsigned long long)s->lanes,
            (unsigned long long)s->fetches, (unsigned long long)s->remaps,
            (unsigned long long)s->hits, (unsigned long long)s->misses,
            (unsigned long long)s->refills, (unsigned long long)s->refill_bytes);
    free(profile);
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    uint8_t *state = calloc(GFX2_COMPACT_BYTES, 1);
    assert(state);
    assert(cons32_devices_configure(state, GFX2_COMPACT_BYTES, CONS32_GRAPHICS_COMPACT,
                                    GFX2_MIN_INPUT, GFX2_MIN_MAP, GFX2_MIN_OUTPUT,
                                    GFX2_MIN_VRAM) == GFX2_COMPACT_BYTES);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    DrawSet set;
    int products[256];
    unsigned wide = !strcmp(argv[1], "wide") ? PP_TEX16 :
                    !strcmp(argv[1], "wide8s") ? PP_TEX8S :
                    !strcmp(argv[1], "wide16s") ? PP_TEX16S :
                    !strcmp(argv[1], "wide32") ? PP_TEX32 : 0;
    bool i4 = wide || !strcmp(argv[1], "products");
    bool gravity = !strcmp(argv[1], "gravity") || !strcmp(argv[1], "gravity_native");
    /* Offset successive 64 KiB textures by one set without changing their contents. */
    unsigned gap = !strcmp(argv[1], "stagger") ? 512 : 0;
    if (i4) {
        draw_set_products(&set, state, products);
        if (wide) {
            wide_products(&set, wide);
        }
    } else if (gravity) {
        assert(argc == 3);
        gravitas_replay(&set, state, argv[2], !strcmp(argv[1], "gravity_native"));
    } else if (argc == 3) {
        title(&set, state, argv[2], strcmp(argv[1], "solid") != 0, !strcmp(argv[1], "title") ? 80 : 0);
    } else {
        synthetic(&set, state, !strcmp(argv[1], "velvet"), gap);
    }
    draw_set_put(&set, state);
    assert(!gfx2_commit(state));
    measured_frame(state, i4, wide);
    assert(!gfx2_reg(state, 0x314) && gfx2_reg(state, 0x324) == 1);
    for (unsigned i = 0; i < 56 * 16; i++) {
        printf("%08x\n", set.slot[i / 16][i % 16]);
    }
    for (unsigned i = 0; i < DRAW_LIST_WORDS; i++) {
        printf("%08x\n", set.list[i]);
    }
    if (i4) {
        uint8_t *vram = gfx2_vram(state) + TARGET_BASE;
        for (unsigned i = 0; i < 256; i++) {
            assert(vram[2 * i] + 256 * vram[2 * i + 1] == products[i]);
            assert(vram[2048 + i] == product_byte(wide, products, i));
        }
    }
    unsigned bytes = i4 ? 4096 : gravity ? 69632 : 640 * 480;
    for (unsigned i = 0; i < bytes; i += 4) {
        printf("%08x\n", le_read(gfx2_vram(state) + TARGET_BASE + i));
    }
    free(state);
    return 0;
}
