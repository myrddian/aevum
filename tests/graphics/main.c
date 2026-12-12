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
    if (check("core", test_core(ctx)) || check("draw", test_draw(ctx)) ||
        check("scene", test_scene(ctx)) || check("text", test_text(ctx)) ||
        (mode == CORE_640 && check("epoch", test_epoch(ctx))) || check("mixed", test_mixed(ctx))) {
        core_close(ctx);
        return 1;
    }
    Print("graphics published\n");
    GetChar();
    return check("close", core_close(ctx));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
