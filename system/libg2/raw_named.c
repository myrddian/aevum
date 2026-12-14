/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#include <string.h>

/* What raw lists name, for g2_asset_free (spec/abi/libg2-v1.md#raw-list-mode): the VRAM surfaces
 * of slots 1 to 31, the slots whose surfaces a set's upload locks take (upload ruling U2). Track
 * a saved result, a running list and a queued list until their publication fences. */

#define WORD3_VALID 0x80000000u
#define WORD3_SPACE_ROLE 0x7070u /* the space, VRAM when 0, and the display role, none when 0 */

typedef struct {
    uint32_t base, size, stride, word3;
} RawSurface;

typedef struct {
    const RawSurface *surfaces; /* NULL until accepted */
    uint32_t stamp;
    bool repeat;
} RawSet;

static RawSurface written[G2_RAW_NAMING_SLOTS + 1u];
static RawSurface snapshots[3][G2_RAW_NAMING_SLOTS + 1u];
static RawSet newest, prior, oldest;
static bool changed;
static uint32_t scene_slots;

void g2_raw_named_reset(void)
{
    newest.surfaces = NULL;
    prior.surfaces = NULL;
    oldest.surfaces = NULL;
    memset(written, 0, sizeof(written));
    scene_slots = 0;
    changed = true;
}

void g2_raw_named_write(uint32_t slot, const uint32_t *words)
{
    if (slot >= 1u && slot <= G2_RAW_NAMING_SLOTS) {
        RawSurface s = {words[0], words[1], words[2], words[3]};
        written[slot] = s;
        uint32_t role = (s.word3 >> 12) & 7u;
        scene_slots &= ~(1u << slot);
        if ((s.word3 & WORD3_VALID) &&
            (role == GFX2_ROLE_SCENE_BACK || role == GFX2_ROLE_SCENE_FRONT)) {
            scene_slots |= 1u << slot;
        }
        changed = true;
    }
}

bool g2_raw_has_scene(void)
{
    return scene_slots != 0;
}

/* Only acceptance rotates the three stamps. Copy changed surfaces into a
 * snapshot referenced by neither of the two surviving submissions. */
void g2_raw_named_commit(uint32_t stamp, bool repeat)
{
    oldest = prior;
    prior = newest;
    if (changed) {
        RawSurface *next = snapshots[0];
        for (uint32_t i = 0; i < 3; i++) {
            if (snapshots[i] != prior.surfaces && snapshots[i] != oldest.surfaces) {
                next = snapshots[i];
                break;
            }
        }
        memcpy(next, written, sizeof(written));
        newest.surfaces = next;
        changed = false;
    }
    newest.stamp = stamp;
    newest.repeat = repeat;
}

/* The end of a surface's extent, BASE + (height - 1) x STRIDE + row bytes; 0 when it wraps. */
static uint32_t extent_end(const RawSurface *s)
{
    static const uint8_t bits[8] = {1, 0, 4, 8, 0, 0, 0, 0};
    uint32_t width = s->size & 0xffffu;
    uint32_t height = s->size >> 16;
    uint32_t row = (width * bits[s->word3 & 7u] + 7u) / 8u;
    uint32_t end = s->base + (height != 0 ? height - 1u : 0u) * s->stride + row;

    return end < s->base ? 0u : end;
}

static bool set_names(const RawSet *set, uint32_t vram, uint32_t bytes)
{
    for (uint32_t slot = 1; slot <= G2_RAW_NAMING_SLOTS; slot++) {
        const RawSurface *s = &set->surfaces[slot];
        if ((s->word3 & WORD3_VALID) == 0 ||
            (!(s->word3 & CONS32_G2_MANAGED) && (s->word3 & WORD3_SPACE_ROLE) != 0)) {
            continue;
        }
        uint32_t end = extent_end(s);
        if (s->base < vram + bytes && (end == 0 || end > vram)) {
            return true;
        }
    }
    return false;
}

/* The newest list counts while it runs freely or its frame is unpublished. The one it replaced
 * counts while its own frame is unpublished, or, if it ran freely, until the newest has started:
 * the old list cannot issue further reads once its successor starts. */
bool g2_raw_names(uint32_t vram, uint32_t bytes)
{
    if (!g2_state.raw || newest.surfaces == NULL) {
        return false;
    }
    bool newest_counts = (newest.repeat && g2_state.free_running) || !gfx2_published(newest.stamp);
    bool prior_counts = prior.surfaces != NULL && (!gfx2_published(prior.stamp) ||
                                                   (prior.repeat && !gfx2_started(newest.stamp)));
    return (newest_counts && set_names(&newest, vram, bytes)) ||
           (prior_counts && set_names(&prior, vram, bytes)) ||
           (oldest.surfaces != NULL && !gfx2_published(oldest.stamp) &&
            set_names(&oldest, vram, bytes));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
