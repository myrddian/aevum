/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_g2.h>
#include <cons32_gfx2.h>
#include <kernel.h>

/* LOSTTEST: loses the graphics device on purpose and checks that the session recovers without a
 * machine reset (ADR 0070 decision 3, a prototype). A raw list LOADs four bytes into map RAM past
 * its end, which faults the scratch RAM: the device resets its engines and raises LOST, the kernel
 * acknowledges it, empties its page tracker and raises the epoch, and LIBG2 returns LOST until
 * g2_restore. Each of ROUNDS rounds then publishes a frame again.
 *
 * The screen is the result, since the shell's text is not in the framebuffer: raster palette
 * entry 0 is yellow while the test runs, green when every check passed, and red with the failing
 * step in the blue channel otherwise. The emulator's model refuses the list at COMMIT instead,
 * so there the test raises LOST with the model's test strobe and says so. */

#define ROUNDS 2u
#define WAIT_MS 2000u
#define SHOW_MS 8000u
#define LOST_TEST 8u /* the emulator's strobe; the RTL refuses it */
#define RUNNING 0xFFFF00u
#define PASSED 0x00FF00u
#define FAILED 0xFF0000u

static uint32_t emulated;

static uint32_t losts(void)
{
    uint32_t stats[CONS32_LOCKS_STATS];

    (void)GraphicsLocks(0, stats);
    return stats[CONS32_LOCKS_LOSTS];
}

static Cons32DeviceStatus colour(uint32_t rgb)
{
    return g2_palette_set(0, 0, &rgb, 1u);
}

/* A 4-byte VRAM source in slot 1, a map RAM target at map_base in slot 2, and the transfer in slot
 * 32, as fpga/test/compact/lost_test.sv builds them; the list is LOAD 32, END. */
static Cons32DeviceStatus load_map(uint32_t map_base, uint32_t *fence)
{
    uint32_t source[16] = {0x100000u, 0x10004u, 4u, 0x80000003u};
    uint32_t target[16] = {0, 0x10004u, 4u, 0x80000023u};
    uint32_t transfer[16] = {1u, 2u, 0, 0, 0, 0, 0x10004u};
    uint32_t list[2] = {0x30000020u, 0};
    Cons32DeviceStatus status = g2_raw_begin();

    target[0] = map_base;
    if (status == CONS32_DEVICE_OK) {
        status = g2_raw_slot(1u, source);
    }
    if (status == CONS32_DEVICE_OK) {
        status = g2_raw_slot(2u, target);
    }
    if (status == CONS32_DEVICE_OK) {
        status = g2_raw_slot(32u, transfer);
    }
    if (status == CONS32_DEVICE_OK) {
        status = g2_raw_words(0, list, 2u);
    }
    return status == CONS32_DEVICE_OK ? g2_raw_commit(0, fence) : status;
}

/* Waits until the kernel has seen LOST and raised the epoch past `epoch`. */
static bool wait_epoch(uint32_t epoch)
{
    for (uint32_t ms = 0; ms < WAIT_MS; ms += 10u) {
        if (GraphicsEpoch() != epoch) {
            return true;
        }
        TaskSleep(10u);
    }
    return false;
}

/* Publishes an END frame that flips the raster, then leaves raw mode. */
static bool publish(void)
{
    uint32_t fence = 0, code = 1u, index, cost;

    return g2_raw_begin() == CONS32_DEVICE_OK &&
           g2_raw_commit(CONS32_G2_RAW_FLIP_RASTER, &fence) == CONS32_DEVICE_OK &&
           g2_frame_wait(fence, CONS32_G2_PUBLISHED, WAIT_MS) == CONS32_DEVICE_OK &&
           g2_raw_result(&code, &index, &cost) == CONS32_DEVICE_OK && code == 0 &&
           g2_raw_end() == CONS32_DEVICE_OK;
}

/* Overruns map RAM, or on the model raises LOST with its strobe. Returns 0 or the failing step. */
static uint32_t lose(void)
{
    uint32_t fence = 0;
    Cons32DeviceStatus status = load_map(*CONS32_GFX2_TRAM_MAP_SIZE, &fence);

    if (status == CONS32_DEVICE_INVALID) {
        emulated = 1u; /* the model refused the overrun at COMMIT */
        (void)g2_raw_end();
        uint32_t keep = *CONS32_GFX2_CONTROL & (CONS32_GFX2_STOP | CONS32_GFX2_ONCE);
        *CONS32_GFX2_CONTROL = keep | LOST_TEST;
        return 0;
    }
    return status == CONS32_DEVICE_OK || status == CONS32_DEVICE_LOST ? 0 : 2u;
}

/* What the session sees after the loss: LOST from LIBG2, the bit acknowledged, the epoch raised
 * once with the session still the owner, one LOST counted and the asset marked lost. */
static uint32_t seen(uint32_t asset, uint32_t epoch, uint32_t before)
{
    Cons32G2Asset info;

    if (colour(RUNNING) != CONS32_DEVICE_LOST) {
        return 4u;
    }
    if ((*CONS32_GFX2_STATUS & CONS32_GFX2_LOST) != 0) {
        return 5u;
    }
    if (GraphicsEpoch() != epoch + 1u || GraphicsOwned() != 1 || losts() != before + 1u) {
        return 6u;
    }
    if (g2_asset_info(asset, &info) != CONS32_DEVICE_OK || info.lost != 1u) {
        return 7u;
    }
    return 0;
}

/* One loss and recovery. Returns 0, or step plus the failing check. */
static uint32_t round_trip(uint32_t asset, uint32_t step)
{
    uint32_t epoch = GraphicsEpoch(), before = losts();
    uint32_t failed = publish() ? lose() : 1u;

    if (failed == 0 && !wait_epoch(epoch)) {
        failed = 3u;
    }
    if (failed == 0) {
        failed = seen(asset, epoch, before);
    }
    if (failed == 0 && (g2_restore() != CONS32_DEVICE_OK || colour(RUNNING) != CONS32_DEVICE_OK)) {
        failed = 8u;
    }
    if (failed == 0 && !publish()) {
        failed = 9u;
    }
    if (failed == 0 && GraphicsEpoch() != epoch + 1u) {
        failed = 10u;
    }
    return failed == 0 ? 0 : step + failed;
}

static uint32_t run(void)
{
    static const uint8_t bytes[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    uint32_t asset = 0, done = 0, failed = 0;

    if (colour(RUNNING) != CONS32_DEVICE_OK ||
        g2_asset_alloc(4096u, 0, &asset) != CONS32_DEVICE_OK) {
        return 1u;
    }
    for (uint32_t n = 0; n < ROUNDS && failed == 0; n++) {
        if (g2_asset_upload(asset, 0, bytes, 16u, &done) != CONS32_DEVICE_OK) {
            return 2u;
        }
        failed = round_trip(asset, 16u * (n + 1u));
    }
    return failed;
}

int main(void)
{
    if (g2_open(CONS32_G2_640, 0) != CONS32_DEVICE_OK) {
        Print("LOSTTEST open failed\n");
        return 1;
    }
    uint32_t failed = run();
    if (failed != 0) {
        (void)g2_restore();
    }
    (void)colour(failed == 0 ? PASSED : FAILED | failed);
    (void)publish();
    if (failed == 0) {
        Print("LOSTTEST %u rounds passed%s\n", ROUNDS, emulated ? " (emulated LOST)" : "");
    } else {
        Print("LOSTTEST failed at step %u\n", failed);
    }
    TaskSleep(SHOW_MS);
    (void)g2_close();
    return failed == 0 ? 0 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
