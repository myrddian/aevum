/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

/* The upload locks, kept by software (a prototype of ADR 0070 decisions 4 and 5). Every COMMIT
 * and every upload OPEN of LIBGFX and LIBG2 goes through the kernel's page tracker (kernel v15),
 * one table for every task, so a set another task committed through it holds its pages here
 * too. An OPEN whose pages a live set holds is not written: the caller sees result 4 and takes
 * its usual wait, which is also how it takes a refusal with 4 from a device that still tests
 * pages itself. */

static uint32_t last; /* the result of the last OPEN, written or held back */

/* COMMIT, in the caller's commit span after its last working-set write. Returns COMMIT_SEQ. */
uint32_t gfx2_commit_write(void)
{
    return GraphicsCommit();
}

/* One OPEN of [vram, vram + bytes), with interrupts off: the device's result, or 4 with no OPEN
 * for a range a live set holds. */
uint32_t gfx2_upload_open(uint32_t vram, uint32_t bytes)
{
    last = GraphicsUploadOpen(vram, bytes);
    return last;
}

uint32_t gfx2_upload_result(void)
{
    return last;
}

/* Probes only: the tracker's counters, and shadow mode, in which every OPEN reaches the device. */
void gfx2_pages_probe(uint32_t shadow, uint32_t *stats)
{
    (void)GraphicsLocks(shadow, stats);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
