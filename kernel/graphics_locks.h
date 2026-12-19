/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_KERNEL_GRAPHICS_LOCKS_H
#define CONS32_KERNEL_GRAPHICS_LOCKS_H

/* The graphics page tracker and device LOST (spec/abi/kernel-v15.md, a prototype of ADR 0070
 * decisions 3 to 5). The tracker keeps, for every set committed through it by any task, the
 * set's VRAM reference mask, and holds back an upload OPEN that touches a page a live set holds,
 * as the device's page locks do (spec/devices/mmio-v14-upload.md). A device LOST empties it.
 * Every routine runs on a V2 machine with interrupts off, and none takes the kernel lock, so a
 * library may call the exports inside its guarded spans. */

#include "kernel.h"

#define LOCK_PAGE_SHIFT 16u
#define LOCK_MASK_WORDS 8u /* 256 pages of 64 KiB, the 16 MiB of the minimum VRAM_SIZE */

/* A set's reference mask, and the part of it that its saved result keeps while it awaits
 * presentation: the pages of its valid display pairs. */
typedef struct {
    uint32_t stamp;
    uint32_t pages[LOCK_MASK_WORDS];
    uint32_t frame[LOCK_MASK_WORDS];
} LockSet;

/* graphics_locks_mask.c: the working set's masks, read from the descriptor bank. */
void graphics_locks_measure(LockSet *set);
bool graphics_locks_touch(const uint32_t *mask, uint32_t vram, uint32_t bytes);

/* graphics_locks.c: COMMIT through the tracker, for the kernel's own bind frame too, and the
 * table emptied, by a LOST. */
uint32_t graphics_locks_commit(void);
void graphics_locks_empty(void);
void graphics_locks_count_lost(void);

/* graphics_lost.c: a LOST seen in GFX_STATUS is acknowledged once, the tracker emptied and the
 * epoch raised. Called from the vertical-blank interrupt and from GraphicsEpoch. */
void graphics_lost_poll(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
