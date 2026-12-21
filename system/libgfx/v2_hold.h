/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_LIBGFX_V2_HOLD_H
#define CONS32_LIBGFX_V2_HOLD_H

#include "copper.h"
#include <cons32_gfx2.h>

typedef struct {
    uint32_t moves[COPPER_WORDS];
    uint32_t count;
    uint32_t height, widths[3];
    uint32_t initial[3][8];
    uint32_t chunk[CONS32_GFX2_UPLOAD_CHUNK / 4u];
} SceneCopper;

void gfx2_copy_copper(SceneCopper *copy);
SceneCopper *gfx2_exchange_copper(SceneCopper *replacement);
void gfx2_hold_scene(Gfx2Scene *scene);
Cons32DeviceStatus gfx2_replay_scene(Gfx2Scene *scene);

/* The only session with persistent raster pages is the V2 hardware owner. */
void gfx2_hold_open(void);
void gfx2_hold_close(void);
bool gfx2_epoch_current(void);
bool gfx2_session_current(void);
int32_t gfx2_session_settle(void);
bool gfx2_session_take(uint32_t flags);
Cons32DeviceStatus gfx2_session_slot(void);
Cons32DeviceStatus gfx2_session_poll(uint32_t stamp, uint32_t event);
Cons32DeviceStatus gfx2_recover(bool sleeps);
void gfx2_rebind(void);
void gfx2_hold_palette(uint32_t bank, uint32_t index, uint32_t rgb);
void gfx2_hold_map(uint32_t address, uint32_t value);

/* Committed batches and packed raster and bitmap uploads in execution order. */
void gfx2_history_reset(void);
void gfx2_history_upload(uint32_t address, const uint32_t *words, uint32_t bytes);
void gfx2_history_frame(const Gfx2SurfaceKey *keys, uint32_t surfaces, const Gfx2Transfer *commands,
                        uint32_t count, bool flip);
Cons32DeviceStatus gfx2_history_replay(void);
bool gfx2_history_full(void);
void gfx2_batch_rewrite(void);
uint32_t gfx2_write_transfer(uint32_t index, uint32_t at, const Gfx2Transfer *t,
                             Gfx2Copies *copies, const Gfx2SurfaceKey *keys);
void gfx2_write_batch(const Gfx2SurfaceKey *keys, uint32_t surfaces, const Gfx2Transfer *commands,
                      uint32_t count);
Cons32DeviceStatus gfx2_replay_frame(const Gfx2SurfaceKey *keys, uint32_t surfaces,
                                     const Gfx2Transfer *commands, uint32_t count, bool flip);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
