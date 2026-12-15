// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Compact MiSTer PP fill rate. Run from the shell with exclusive graphics ownership.
// Each iteration covers all 640x480 pixels. Only the last draw in each band is exported.
#include <cons32.h>
#include <cons32_g2.h>
#include <cons32_gfx2.h>
#include <kernel.h>

#define WIDTH 640u
#define HEIGHT 480u
#define PROGRAM 160u
#define TRIALS 3
#define TIMEOUT 180u

static uint32_t rgb[256];
static uint32_t ticks[2][TRIALS][3];

static void program(uint32_t gradient)
{
    volatile uint32_t *code = CONS32_GFX2_SLOT(PROGRAM);
    // Fresh group registers read as zero. OUT alone writes index 0 in all four lanes.
    // LDX then OUT writes a repeating ramp. Neither matches NOP/LDI, NOP/OUT.
    code[0] = 0;
    code[1] = gradient ? (21u << 26) : (23u << 26);
    code[2] = 0;
    code[3] = 23u << 26;
}

static void list(uint32_t gradient, uint32_t count)
{
    volatile uint32_t *words = CONS32_GFX2_LIST;
    CONS32_GFX2_SLOT(0)[5] = 0x11u;          // Existing G2 raster pair, flip on publish.
    words[0] = 0x11000000u | (gradient << 8) | PROGRAM;
    words[1] = 0x22010001u;                 // BANDS on slot 1 (raster back).
    words[2] = 32768u / WIDTH;
    words[3] = 0x04000000u | count;          // LOOP repeats the PP draw, not ENDB.
    words[4] = 0x20020000u;
    words[5] = 0;
    words[6] = (HEIGHT << 16) | WIDTH;
    words[7] = 0x05000000u;
    words[8] = 0x23000000u;
    words[9] = 0;
}

static int measure(uint32_t *elapsed)
{
    uint32_t blank = *CONS32_VIDEO_FRAME;
    uint32_t started = *CONS32_GFX2_FRAME_STARTED;
    uint32_t published = *CONS32_GFX2_FRAME_PUBLISHED;
    uint32_t status, begin;

    // Validate with dispatch stopped. Time from release to retirement, excluding VBlank.
    *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE;
    *CONS32_GFX2_COMMIT = 1;
    do {
        status = *CONS32_GFX2_STATUS;
        if (CONS32_GFX2_COMMIT_STATE(status) == CONS32_GFX2_COMMIT_REFUSED ||
            *CONS32_VIDEO_FRAME - blank > TIMEOUT) {
            return 1;
        }
    } while (CONS32_GFX2_COMMIT_STATE(status) != CONS32_GFX2_COMMIT_PENDING);

    begin = TimeEdges();
    *CONS32_GFX2_CONTROL = CONS32_GFX2_ONCE;
    while (*CONS32_GFX2_FRAME_STARTED == started) {
        if (*CONS32_VIDEO_FRAME - blank > TIMEOUT) return 2;
    }
    while (CONS32_GFX2_FRAME_STATE(*CONS32_GFX2_STATUS) == CONS32_GFX2_FRAME_RUNNING) {
        if (*CONS32_VIDEO_FRAME - blank > TIMEOUT) return 3;
    }
    *elapsed = TimeEdges() - begin;
    while (*CONS32_GFX2_FRAME_PUBLISHED == published) {
        if ((*CONS32_GFX2_STATUS & CONS32_GFX2_LIST_ERROR) ||
            *CONS32_VIDEO_FRAME - blank > TIMEOUT) return 4;
    }
    if (*CONS32_GFX2_FRAME_STARTED != started + 1 ||
        *CONS32_GFX2_FRAME_PUBLISHED != published + 1 ||
        *CONS32_GFX2_PUBLISHED_COMMIT != *CONS32_GFX2_COMMIT_SEQ) return 5;
    return 0;
}

static int run(uint32_t gradient)
{
    for (uint32_t trial = 0; trial < TRIALS; trial++) {
        for (uint32_t n = 0; n < 3; n++) {
            program(gradient);
            list(gradient, n == 0 ? 1 : n == 1 ? 16 : 64);
            int error = measure(&ticks[gradient][trial][n]);
            if (error) return error;
        }
    }
    TaskSleep(2200);
    return 0;
}

// 48 extra 640x480 draws at 16 guest ticks/us. Extend the quotient
// by three decimal digits without overflowing 32 bits, then round.
static uint32_t kpix(uint32_t delta)
{
    uint32_t q = 235929600u / delta;
    uint32_t rem = 235929600u % delta;
    for (uint32_t i = 0; i < 3; i++) {
        rem *= 10;
        q = q * 10 + rem / delta;
        rem %= delta;
    }
    return q + (rem * 2 >= delta);
}

static void report(uint32_t gradient)
{
    Print(gradient ? "LDX + OUT\n" : "OUT\n");
    for (uint32_t i = 0; i < TRIALS; i++) {
        uint32_t *t = ticks[gradient][i];
        uint32_t delta = t[2] - t[1];
        if (t[2] <= t[1] || t[1] <= t[0]) {
            Print("Invalid timing sample\n");
        } else {
            uint32_t rate = kpix(delta);
            Print("%u  %u  %u  %u kpix/s\n", t[0], t[1], t[2], rate);
        }
    }
}

int main(void)
{
    if (!(*CONS32_GFX2_STATUS & CONS32_GFX2_INLINE_CP) ||
        g2_open(CONS32_G2_640, 0) != CONS32_DEVICE_OK) return 10;
    for (uint32_t i = 0; i < 256; i++) {
        rgb[i] = (i << 16) | ((255u - i) << 8) | 0x80u;
    }
    int error = 0;
    if (g2_palette_set(CONS32_G2_PALETTE_RASTER, 0, rgb, 256) != CONS32_DEVICE_OK) error = 11;
    if (!error) error = run(0);
    if (!error) error = run(1);
    if (g2_close() != CONS32_DEVICE_OK && !error) error = 12;
    if (error) {
        Print("PP fill failed %d\n", error);
        return error;
    }
    Print("640x480 PP, 16 MHz ticks for 1 / 16 / 64 draws\n");
    report(0);
    report(1);
    return 0;
}
