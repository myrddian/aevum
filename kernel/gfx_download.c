/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "driver_request.h"
#include "gfx_device.h"
#include "seq_internal.h"

#include <cons32_gfx2.h>

/* The graphics driver's DOWNLOAD (ADR 0076): PP job data into the caller's memory. The kernel
 * owns the compact DMA banks (ADR 0075), so no program drives them, and the kernel pops the PP's
 * data port itself. The port's FIFO holds only a few words, so a DMA job per burst costs far more
 * in setup than it saves: measured on a 64 KiB download, a job a burst took 29.4M edges, the
 * program's own bank 3.6M, and this loop 2.8M. One request moves a whole download, waiting for
 * the PP as it makes words available, and checks the FIFO before each word, since a fault can
 * flush it between reads. */

#define DOWNLOAD_MAX_WORDS 16384u
#define DOWNLOAD_IDLE_POLLS 256u
#define POP_WORDS 16u

static int32_t pop_words(uint32_t out, uint32_t words)
{
    uint32_t block[POP_WORDS];
    uint32_t done = 0;
    uint32_t idle = 0;

    while (done < words && idle < DOWNLOAD_IDLE_POLLS) {
        uint32_t n = 0;

        while (n < POP_WORDS && done + n < words && *CONS32_GFX2_JOB_AVAILABLE != 0) {
            block[n++] = *CONS32_GFX2_JOB_DATA;
        }
        if (n == 0) {
            idle++;
            continue;
        }
        idle = 0;
        if (driver_caller.copy_out(out + done * 4u, block, n * 4u) != 0) {
            return KERR_FAULT;
        }
        done += n;
    }
    return done != 0 ? (int32_t)done : KERR_BUSY;
}

/* DOWNLOAD(out, words): pops up to words words into out as the PP makes them available and
 * returns how many, fewer once none has arrived for DOWNLOAD_IDLE_POLLS reads; KERR_BUSY when
 * none did, KERR_REFUSED without the graphics claim, KERR_INVALID for no words, too many or an
 * unaligned out. */
int32_t gfx_download(uint32_t out, uint32_t words, uint32_t c)
{
    (void)c;
    if (!gfx_device_v2 || !graphics_owned(sched_current())) {
        return KERR_REFUSED;
    }
    if (words == 0 || words > DOWNLOAD_MAX_WORDS || (out & 3u) != 0) {
        return KERR_INVALID;
    }
    return pop_words(out, words);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
