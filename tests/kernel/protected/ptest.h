/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_TESTS_PTEST_H
#define AEVUM_TESTS_PTEST_H

/* What the protected test kernel (main.c) and its protected program (ptest.c) share: the words of
 * the parameter page, the modes and the exit codes. */

enum {
    PTEST_MODE,       /* PTEST_FULL, PTEST_FAULT or PTEST_DEVICE */
    PTEST_FILE_SIZE,  /* FileSize(PTEST_PATH) as the kernel task sees it */
    PTEST_POOL_PAGES, /* MemInfo's pool_pages_total */
    PTEST_UNKNOWN,    /* a service number with a stub that is no export */
    PTEST_SPIN,       /* the spin result the interrupt test must reproduce */
    PTEST_EVENT,      /* the event the test kernel pushed to the system console */
    PTEST_GRAPHICS,   /* 1 on a Graphics V2 machine */
    PTEST_ADDRESS,    /* the register that PTEST_ABSENT_* accesses */
    PTEST_PARAMS
};

#define PTEST_BANK 5u
#define PTEST_PAIRS 4u
#define PTEST_FULL 0u
#define PTEST_FAULT 1u
#define PTEST_DEVICE 2u /* reads the sound page without the claim */
#define PTEST_COMMIT 3u /* stores to the graphics COMMIT doorbell */
#define PTEST_ABSENT_STORE 6u /* stores to PTEST_ADDRESS, holding the screen and the sound */
#define PTEST_ABSENT_LOAD 7u  /* loads from it */
#define PTEST_ABSENT_BYTE 8u  /* loads a byte from it */
#define PTEST_CONSOLE 1 /* the system console */
#define PTEST_SOUND_STATUS 0xF005B00Cu
#define PTEST_SOUND_RESONANCE 0xF005B014u
#define PTEST_GFX_COMMIT 0xF005C30Cu
#define PTEST_GFX_SLOT 0xF0260100u
#define PTEST_GFX_ABSENT 0xF005C090u   /* no such register: the bus answers ERROR */
#define PTEST_SOUND_ABSENT 0xF005BFF0u /* nor this one */
#define PTEST_PASS 0x600D
#define PTEST_PATH "/BIN/SHELL"
#define PTEST_SCRATCH "/PTEST.TMP" /* written, renamed and deleted by the file checks */
#define PTEST_RENAMED "/PTEST2.TMP"
#define PTEST_FILE_BYTES 600u
#define PTEST_READ_BYTES 64u /* fewer than PTEST_PATH holds */
#define PTEST_SENTINEL 0x5Au /* a byte just past a read buffer, which the read must leave */
#define PTEST_SPIN_STEPS 1500u
#define PTEST_SPIN_MS 40u
#define PTEST_BURST 8u
#define PTEST_DEEP_WORDS 2048u /* 8 KiB of locals, below the stack's top page */

/* ptest_graphics.c: graphics from user mode, 0 or an exit code from 90. */
int32_t ptest_transfers(void);
int32_t ptest_graphics(const uint32_t *params);

/* A register-heavy loop with no calls. An interrupt taken inside it must leave the result as an
 * uninterrupted run computes it. */
static uint32_t ptest_spin(uint32_t steps)
{
    uint32_t a = 0;
    uint32_t b = 1;
    uint32_t c = 2;
    uint32_t d = 3;
    uint32_t i;

    for (i = steps; i != 0; i--) {
        a = a * 5u + i;
        b ^= a + (b << 3);
        c += b ^ i;
        d = d * 3u + (c >> 2);
    }
    return a ^ b ^ c ^ d;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
