/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_CORE_INTERNAL_H
#define CONS32_CORE_INTERNAL_H

#include <cons32_gfxcore.h>
#include <stdbool.h>
#include <stddef.h>

/* Internal, task-local interface between CORE and the managed libraries. A contribution
 * validates the frame once, takes a mark and rolls back on any reservation failure. */
typedef struct {
    uint32_t words, slots, surfaces, flips, commands, edges, bytes;
    uint32_t hooks, uploads, borrows, constants, batches, result_bytes, compute_words;
    uint8_t bound[8];
} GcMark;

bool gc_buffer(const void *ptr, uint32_t bytes);
bool gc_bytes(const void *ptr, uint32_t bytes);
bool gc_context(CoreContext ctx);
bool gc_frame(CoreFrame *frame);
CoreContext gc_context_id(void);
uint32_t gc_frame_id(void);
uint32_t gc_epoch(void);
uint32_t gc_gen(void);
uint32_t gc_output(void);

/* Use after validating the caller. Views carry byte offsets relative to the allocation. */
bool gc_view(CoreView view, CoreSurface *out);
CoreResource gc_resource(CoreView view);
CoreView gc_borrow(CoreView parent, CoreRect bounds);
Cons32DeviceStatus gc_pin_status(CoreResource resource);
Cons32DeviceStatus gc_font_read(uint8_t *bytes);

void gc_mark(GcMark *mark);
void gc_rollback(const GcMark *mark);
bool gc_charge(uint32_t commands, uint32_t edges, uint32_t bytes);
bool gc_words(const uint32_t *words, uint32_t count);
uint32_t gc_slot(const uint32_t *words, uint32_t count);
uint32_t gc_surface(CoreView view, uint32_t write);

/* Callback occurs once per (fn, id), with zero for discard or loss. Deferred row data
 * is tightly packed, frozen by its owner until the callback. Stride is the VRAM stride. */
typedef void (*GcHook)(uint32_t id, CoreFence fence);
typedef void (*GcCleanup)(void);
bool gc_on_close(GcCleanup fn);
bool gc_hook(GcHook fn, uint32_t id);
bool gc_defer_upload(CoreResource res, uint32_t offset, const uint8_t *bytes, uint32_t count,
                     uint32_t rows, uint32_t stride);

bool gc_in_bands(void);
void gc_pp_finish(void);
void gc_pp_reset(bool lost);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
