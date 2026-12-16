/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_CORE_STORAGE_H
#define CONS32_CORE_STORAGE_H

#include "core_internal.h"
#include "scene.h"

#include <cons32_g2.h>

#define GC_VIEWS 128u
#define GC_RESOURCES 64u
#define GC_SURFACES 31u
#define GC_DESCRIPTORS 223u /* slot 255 belongs to G2 */
#define GC_LIST 1024u
#define GC_COST_MAX 16000000u
#define GC_HOOKS 256u
#define GC_UPLOADS 256u

typedef struct {
    CoreResource id;
    uint32_t space, base, bytes, asset;
    CoreFence last;
} GcAllocation;

typedef struct {
    CoreView id, parent;
    CoreResource resource;
    CoreSurface surface;
    CoreFence last;
    bool borrowed;
} GcView;

typedef struct {
    GcHook callback;
    uint32_t id;
} GcNotice;

typedef struct {
    CoreResource resource;
    uint32_t offset, count, rows, stride;
    const uint8_t *bytes;
} GcUpload;

/* Descriptor data are stored as a prefix with implicit zero padding. Separate lengths
 * let short draws avoid clearing or comparing unused words on the guest CPU. */
typedef struct {
    uint32_t list[GC_LIST];
    uint32_t data[255][16];
    uint8_t length[255];
} GcBank;

typedef struct {
    const GcSpriteBatch *batch;
    uint32_t first, word;
} GcSpan;

typedef struct {
    CoreContext id;
    int32_t owner;
    CoreCaps caps;
    CoreStatus status;
    uint32_t epoch, token;
    bool lost, compact;
    GcMark draft;
    GcSpan spans[GC_DESCRIPTORS];
    uint8_t constant_slots[GC_DESCRIPTORS];
    uint16_t lengths[GC_DESCRIPTORS];
    GcBank bank;
    CoreView surface[GC_SURFACES + 1u];
    GcNotice notice[GC_HOOKS];
    GcUpload upload[GC_UPLOADS];
    CoreView borrowed[GC_VIEWS];
} GcState;

extern GcState gc_state;

bool gc_shortage(uint32_t budget, uint32_t required, uint32_t available);
Cons32DeviceStatus gc_result(Cons32DeviceStatus status);
void gc_retire(CoreFence fence);
void gc_expire(void);
void gc_expire_fences(void);
GcAllocation *gc_allocation(CoreResource id);
GcView *gc_lookup(CoreView id);
void gc_drop_views(CoreResource resource);
Cons32DeviceStatus gc_poll(CoreFence fence);
Cons32DeviceStatus gc_uploads(void);
void gc_backend_reset(void);
void gc_clear_lists(void);
uint32_t gc_motion_cost(GcSpriteBatch *batch, uint32_t index);
Cons32DeviceStatus gc_repeat(GcSpriteBatch *batch, uint32_t first, uint32_t flips,
                             uint32_t base_cost, uint32_t *stamp);
bool gc_fence_available(void);
CoreFence gc_issue(uint32_t stamp, uint32_t cost);
Cons32DeviceStatus gc_open_draft(CoreContext ctx, CoreFrame *frame);
void gc_new_draft(void);
bool gc_exact_list(void);
void gc_accept_list(bool accepted);
uint32_t gc_scroll_slot(uint32_t index);
Cons32DeviceStatus gc_recharge(GcSpriteBatch *batch, uint32_t width, uint32_t height,
                               uint32_t rows);
Cons32DeviceStatus gc_download(uint32_t first, uint32_t bytes, uint8_t *out);
Cons32DeviceStatus gc_flush(uint32_t *stamp);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
