/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <aevum_g2_driver.h>
#include <aevum_gfx2.h>
#include <aevum_gfxcore.h>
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
int test_epoch(CoreContext ctx);

static int check(const char *name, int status)
{
    if (status) {
        Print("graphics failed %s %d\n", name, status);
    }
    return status;
}

/* V2 finds a bad command once the frame runs, so the commit is accepted, with every patch written,
 * and the wait for its frame reports the refusal. */
static int patch_refusal(void)
{
    uint32_t bad = 0x41000000u, fence = 7, written = 0;
    AevumG2Patch edits[17];
    for (uint32_t i = 0; i < 17; i++) {
        edits[i].slot = 254;
        edits[i].word = i % 16;
        edits[i].value = i + 1;
    }
    if (g2_open(AEVUM_G2_640, 0) || g2_raw_begin() || g2_driver_words(0, &bad, 1)) {
        return __LINE__;
    }
    if (g2_driver_patch_commit(edits, 17, 0, &fence, &written) != AEVUM_DEVICE_OK ||
        fence == 7 || written != 17 || AEVUM_GFX2_SLOT(254)[0] != 17 ||
        AEVUM_GFX2_SLOT(254)[15] != 16) {
        return __LINE__;
    }
    if (g2_frame_wait(fence, AEVUM_G2_PUBLISHED, 1000) != AEVUM_DEVICE_INVALID) {
        return __LINE__;
    }
    return g2_raw_end() || g2_close();
}

int main(int argc, char **argv)
{
    CoreContext ctx;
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
    if (argc == 2 && !strcmp(argv[1], "epoch")) {
        int result = check("epoch", test_epoch(ctx));
        core_close(ctx);
        return result;
    }
    if (argc == 2 && !strcmp(argv[1], "compute")) {
        int result = check("compute", test_compute(ctx));
        core_close(ctx);
        return result;
    }
    if (check("core", test_core(ctx)) ||
        check("draw", test_draw(ctx)) || check("scene", test_scene(ctx)) ||
        check("text", test_text(ctx)) || check("mixed", test_mixed(ctx))) {
        core_close(ctx);
        return 1;
    }
    Print("graphics published\n");
    GetChar();
    CoreContext next;
    if (check("close", core_close(ctx)) ||
        g2_open(mode, 0) != AEVUM_DEVICE_BUSY ||
        core_open(mode ^ 1u, 0, &next) != AEVUM_DEVICE_BUSY ||
        check("reopen", core_open(mode, 0, &next))) {
        return 1;
    }
    CoreCaps caps;
    if (ctx == next || core_caps(ctx, &caps) != AEVUM_DEVICE_INVALID ||
        core_caps(next, &caps) || core_open(mode, 0, &ctx) != AEVUM_DEVICE_BUSY) {
        return 1;
    }
    return check("reclose", core_close(next));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
