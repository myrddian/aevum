/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>
#include <stdint.h>
#include "../../../kernel/seq_abi.h"
#include "ptest.h"

static uint32_t pattern[4] = {0x89ABCDEFu, 0x11223344u, 0x50607080u, 0xAABBCCDDu};

static int32_t lanes(volatile uint32_t *slot)
{
    volatile uint8_t *bytes = (volatile uint8_t *)slot;
    volatile uint16_t *half = (volatile uint16_t *)slot;

    *slot = pattern[0];
    if (bytes[1] != 0xCDu || ((volatile int8_t *)bytes)[3] != -119 ||
        half[1] != 0x89ABu || ((volatile int16_t *)half)[0] != -12817) {
        return 101;
    }
    bytes[1] = 0x67u;
    half[1] = 0x1234u;
    if (*slot != 0x123467EFu) {
        return 102;
    }
    if (__builtin_fillb(bytes + 1, 0x77u, 6u) || *slot != 0x777777EFu ||
        __builtin_moveb(bytes + 1, (uint8_t *)pattern, 6u) || *slot != 0xABCDEFEFu) {
        return 103;
    }
    if (__builtin_outw(slot, pattern, 4u) || *slot != pattern[3]) {
        return 104;
    }
    return 0;
}

static int32_t rectangles(volatile uint32_t *slot)
{
    uint32_t copy[8] = {PTEST_GFX_SLOT, (uint32_t)pattern, 8, 4, 4, 3, 0, 0};
    uint32_t fill[8] = {PTEST_GFX_SLOT + 1u, 0x6A, 8, 0, 2, 3, 0, 0};

    if (__builtin_mover(copy) || slot[0] != pattern[0] || slot[2] != pattern[1] ||
        slot[4] != pattern[2]) {
        return 105;
    }
    if (__builtin_fillr(fill) || slot[0] != 0x896A6AEFu || slot[2] != 0x116A6A44u ||
        slot[4] != 0x506A6A80u) {
        return 106;
    }
    return 0;
}

/* COPY only from the pinned private DATA run. A forged offset cannot
 * become a physical address, and edits after prepare cannot retarget it. */
static int32_t dma(volatile uint32_t *slot)
{
    uint32_t list[4] = {0x30000000u, 0, 0, 0};
    uint32_t desc[4] = {16, PTEST_GFX_SLOT, 4, 0};
    SeqConfig cfg = {list, 2, desc, 1, 16, SEQ_AUTH_GRAPHICS, 0, 0};
    SeqStatusInfo info;
    int32_t job;

    if (SeqPrepareGraphics(&cfg, pattern) != KERR_INVALID) {
        return 107;
    }
    list[0] = 0x1005C30Cu;
    if (SeqOpen(&cfg) != KERR_REFUSED) {
        return 111;
    }
    list[0] = 0x30000000u;
    desc[0] = 0;
    job = SeqPrepareGraphics(&cfg, pattern);
    desc[1] = 0;
    list[0] = 0;
    if (job <= 0 || SeqStartGraphics(job) || SeqWait(job, SEQ_EVENT_DONE, 500, &info) ||
        info.error || SeqClose(job) || slot[0] != pattern[0] || slot[3] != pattern[3]) {
        return 108;
    }
    return 0;
}

static int32_t data_view(void)
{
    uint32_t list[4] = {0x50000003u, 0, 0, 0};
    SeqConfig cfg = {list, 2, 0, 0, 4, 0, 0, 0};
    SeqStatusInfo info;
    uint32_t addr, bytes;
    int32_t job = SeqOpen(&cfg);

    if (job <= 0 || SeqData(job, &addr, &bytes) || bytes != 4u ||
        addr != 0x00800000u + ((uint32_t)job & 3u) * 0x100000u || *(uint32_t *)addr != 0) {
        return 109;
    }
    *(uint32_t *)addr = 1234;
    if (SeqWait(job, 8, 500, &info) || !(info.events & 8u) ||
        SeqStatus(job, &info) || *(uint32_t *)addr != 1234u || SeqClose(job) ||
        SeqStatus(job, &info) != KERR_INVALID || TaskInfo(TaskId(), (KTaskInfo *)addr) != KERR_FAULT) {
        return 110;
    }
    return 0;
}

int32_t ptest_transfers(void)
{
    volatile uint32_t *slot = (volatile uint32_t *)PTEST_GFX_SLOT;
    int32_t rc = lanes(slot);

    if (!rc) {
        rc = rectangles(slot);
    }
    if (!rc) {
        rc = dma(slot);
    }
    if (!rc) {
        rc = data_view();
    }
    return rc;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
