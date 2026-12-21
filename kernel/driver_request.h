/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_DRIVER_REQUEST_H
#define CONS32_DRIVER_REQUEST_H

#include "kernel.h"

/* Driver requests (ADR 0076). Each driver's operations take three argument words. */
typedef int32_t (*DriverOp)(uint32_t a, uint32_t b, uint32_t c);

typedef struct DriverTable {
    const DriverOp *ops;
    uint32_t count;
} DriverTable;

/* How a request reaches its caller's memory: directly for a privileged task, through the
 * caller's tables for a protected one (kernel/protected/services_graphics.c sets it). */
typedef struct DriverCaller {
    bool (*is_protected)(void);
    int32_t (*copy_in)(void *dst, uint32_t va, uint32_t bytes);
    int32_t (*copy_out)(uint32_t va, const void *src, uint32_t bytes);
} DriverCaller;

extern DriverCaller driver_caller;
int32_t gfx_apply_patch(const uint32_t *pairs, uint32_t count, uint32_t epoch);
int32_t gfx_apply_sprite(const uint32_t *words, uint32_t flips, uint32_t binding);
int32_t gfx_settle(uint32_t seq, uint32_t epoch, uint32_t flags);
int32_t gfx_take_part(uint32_t stamp, uint32_t epoch, uint32_t flags);
int32_t gfx_prepare_gates(uint32_t part, uint32_t flip, uint32_t size);
extern const DriverTable gfx_requests; /* gfx_requests.c, driver 1 */
int32_t gfx_download(uint32_t out, uint32_t words, uint32_t c); /* gfx_download.c */

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
