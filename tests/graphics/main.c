/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_g2_driver.h>
#include <cons32_gfx2.h>
#include <cons32_gfxcore.h>
#include <kernel.h>
#include <string.h>

int test_core(CoreContext ctx);
int test_compute(CoreContext ctx);
int test_io(CoreContext ctx);
int test_downloads(CoreContext ctx);
int test_numbers(CoreContext ctx);
int test_fields(CoreContext ctx);
int test_draw(CoreContext ctx);
int test_scene(CoreContext ctx);
int test_text(CoreContext ctx);
int test_mixed(CoreContext ctx);
int test_borrower(void);
int test_epoch(CoreContext ctx);

static int check(const char *name, int status)
{
    if (status) {
        Print("graphics failed %s %d\n", name, status);
    }
    return status;
}

/* A refusal preserves the fence and reports the
 * writes in both the full guard and the final commit guard. */
static int patch_refusal(void)
{
    uint32_t bad = 0x41000000u, fence = 7, written = 0;
    Cons32G2Patch edits[17];
    for (uint32_t i = 0; i < 17; i++) {
        edits[i].slot = 254;
        edits[i].word = i % 16;
        edits[i].value = i + 1;
    }
    if (g2_open(CONS32_G2_640, 0) || g2_raw_begin() || g2_driver_words(0, &bad, 1)) {
        return __LINE__;
    }
    if (g2_driver_patch_commit(edits, 17, 0, &fence, &written) != CONS32_DEVICE_INVALID ||
        fence != 7 || written != 17 || CONS32_GFX2_SLOT(254)[0] != 17 ||
        CONS32_GFX2_SLOT(254)[15] != 16) {
        return __LINE__;
    }
    return g2_raw_end() || g2_close();
}

static int fill_cells(CoreContext ctx)
{
    CoreRect area = {123, 94, 5, 2};
    uint32_t last = 96 * CONS32_GLYPH_COLUMNS - 1;
    uint32_t before = CONS32_GLYPH_MAP[last - 5];
    if (core_glyph_fill(ctx, area, 7, 8) || CONS32_GLYPH_MAP[last - 5] != before ||
        CONS32_GLYPH_MAP[last - 4] != 8 || CONS32_GLYPH_MAP[last - 1] != 7 ||
        CONS32_GLYPH_MAP[last] != 8 || CONS32_GLYPH_MAP[last - CONS32_GLYPH_COLUMNS] != 8) {
        return __LINE__;
    }
    area.w = 1;
    if (core_glyph_fill(ctx, area, 9, 10) || CONS32_GLYPH_MAP[last - 4] != 10 ||
        CONS32_GLYPH_MAP[last - 3] != 7) {
        return __LINE__;
    }
    area.w = 2;
    if (core_glyph_fill(ctx, area, 11, 12) || CONS32_GLYPH_MAP[last - 4] != 12 ||
        CONS32_GLYPH_MAP[last - 3] != 12 || CONS32_GLYPH_MAP[last - 2] != 7) {
        return __LINE__;
    }
    area.w = 0;
    if (core_glyph_fill(ctx, area, 1, 2)) {
        return __LINE__;
    }
    area.w = -1;
    if (core_glyph_fill(ctx, area, 1, 2) != CONS32_DEVICE_INVALID) {
        return __LINE__;
    }
    area.w = 6;
    if (core_glyph_fill(ctx, area, 1, 2) != CONS32_DEVICE_INVALID ||
        CONS32_GLYPH_MAP[last - 4] != 12) {
        return __LINE__;
    }
    return 0;
}

static int plane(CoreContext ctx, uint32_t mode)
{
    CoreGlyphs cfg = {0, CORE_GLYPH_8X16, 0, 0, 0};
    static const uint32_t cells[] = {10, 11, 99, 12, 13};
    if (mode == CORE_640) {
        CoreRect cell = {1, 1, 1, 1};
        if (core_glyphs(ctx, &cfg) != CONS32_DEVICE_INVALID ||
            core_glyph_fill(ctx, cell, 1, 2) != CONS32_DEVICE_INVALID ||
            core_glyph_rows(ctx, 1, 1, cells, 3, 2, 2) != CONS32_DEVICE_INVALID) {
            return __LINE__;
        }
        return 0;
    }
    if (core_glyphs(ctx, &cfg) || core_glyph_rows(ctx, 1, 1, cells, 3, 2, 2) ||
        CONS32_GLYPH_MAP[2 * CONS32_GLYPH_COLUMNS + 2] != 13 ||
        core_glyph_move(ctx, 1, 2, 1, 1, 2, 2) ||
        CONS32_GLYPH_MAP[2 * CONS32_GLYPH_COLUMNS + 1] != 10 ||
        CONS32_GLYPH_MAP[3 * CONS32_GLYPH_COLUMNS + 1] != 12) {
        return __LINE__;
    }
    if (core_glyph_rows(ctx, 1, 2, cells, 1, 2, 2) != CONS32_DEVICE_INVALID ||
        core_glyph_rows(ctx, 127, 1, cells, 2, 2, 1) != CONS32_DEVICE_INVALID ||
        core_glyph_move(ctx, 2, 2, 1, 2, 2, 1) != CONS32_DEVICE_INVALID ||
        core_glyph_move(ctx, 1, 95, 1, 2, 2, 2) != CONS32_DEVICE_INVALID ||
        core_glyph_load(ctx, 2048, (const uint8_t *)cells, 16) != CONS32_DEVICE_INVALID ||
        CONS32_GLYPH_MAP[2 * CONS32_GLYPH_COLUMNS + 2] != 11) {
        return __LINE__;
    }
    return fill_cells(ctx);
}

int main(int argc, char **argv)
{
    CoreContext ctx;
    if (argc == 2 && !strcmp(argv[1], "borrower")) {
        return test_borrower();
    }
    if (argc == 2 && !strcmp(argv[1], "refusal")) {
        return check("patch refusal", patch_refusal());
    }
    uint32_t mode = argc == 2 && !strcmp(argv[1], "1024") ? CORE_1024 : CORE_640;
    if (check("open", core_open(mode, 0, &ctx))) {
        return 1;
    }
    if (argc == 2 && !strcmp(argv[1], "downloads")) {
        int result = check("downloads", test_downloads(ctx));
        core_close(ctx);
        return result;
    }
    if (argc == 2 && !strcmp(argv[1], "numbers")) {
        int result = check("numbers", test_numbers(ctx));
        core_close(ctx);
        return result;
    }
    if (argc == 2 && !strcmp(argv[1], "fields")) {
        int result = check("fields", test_fields(ctx));
        core_close(ctx);
        return result;
    }
    if (argc == 2 && !strcmp(argv[1], "io")) {
        int result = check("io", test_io(ctx));
        core_close(ctx);
        return result;
    }
    if (argc == 2 && !strcmp(argv[1], "compute")) {
        int result = check("compute", test_compute(ctx));
        core_close(ctx);
        return result;
    }
    if (check("plane", plane(ctx, mode)) || check("core", test_core(ctx)) ||
        check("draw", test_draw(ctx)) || check("scene", test_scene(ctx)) ||
        check("text", test_text(ctx)) || (mode == CORE_640 && check("epoch", test_epoch(ctx))) ||
        check("mixed", test_mixed(ctx))) {
        core_close(ctx);
        return 1;
    }
    Print("graphics published\n");
    GetChar();
    CoreContext next;
    if (check("close", core_close(ctx)) ||
        g2_open(mode, 0) != CONS32_DEVICE_BUSY ||
        core_open(mode ^ 1u, 0, &next) != CONS32_DEVICE_BUSY ||
        check("reopen", core_open(mode, 0, &next))) {
        return 1;
    }
    CoreCaps caps;
    if (ctx == next || core_caps(ctx, &caps) != CONS32_DEVICE_INVALID ||
        core_caps(next, &caps) || core_open(mode, 0, &ctx) != CONS32_DEVICE_BUSY) {
        return 1;
    }
    return check("reclose", core_close(next));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
