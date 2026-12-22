/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"

/* A protected V1 owner's guard checks the scene lease and the route together.
 * Keep the separate lease check for paths without a guarded write. */
static AevumDeviceStatus descriptor_idle(void)
{
    if (!GFX_V2() && !gfx_state.scene && !gfx_state.detached && program_limit() == 0xF0000000u) {
        return gfx_hardware_idle();
    }
    return gfx_scene_idle();
}

static bool background_valid(uint32_t layer, const AevumGfxBackground *value)
{
    uint32_t control = value->control;
    uint32_t mask = layer ? 0x37f7u : 0x7f7u;
    return !(control & ~mask) && ((control >> 4) & 3u) != 3u &&
           ((control >> 6) & 3u) != 3u && ((control & 0x2000u) == 0 || (control & 0x1000u)) &&
           value->scroll_x <= 65535u && value->scroll_y <= 65535u;
}

AevumDeviceStatus gfx_scene_background(uint32_t layer, const AevumGfxBackground *background)
{
    if (layer > 1u || !gfx_word_buffer(background, sizeof(*background))) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumGfxBackground value = *background;
    if (!background_valid(layer, &value)) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = descriptor_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        return gfx2_scene_background(layer, &value);
    }
    uint32_t enabled = gfx_irq_save();
    status = gfx_scene_guard();
    if (status == AEVUM_DEVICE_OK) {
        *AEVUM_BG_SCROLL(layer) = AEVUM_PACK_XY(value.scroll_x, value.scroll_y);
        if (layer == 1u) {
            AEVUM_BG1_MATRIX[0] = (uint32_t)value.matrix.pa;
            AEVUM_BG1_MATRIX[1] = (uint32_t)value.matrix.pb;
            AEVUM_BG1_MATRIX[2] = (uint32_t)value.matrix.pc;
            AEVUM_BG1_MATRIX[3] = (uint32_t)value.matrix.pd;
            *AEVUM_BG1_REF_X = (uint32_t)value.ref_x;
            *AEVUM_BG1_REF_Y = (uint32_t)value.ref_y;
        }
        *AEVUM_BG_CONTROL(layer) = value.control;
    }
    gfx_irq_restore(enabled);
    return status;
}

static bool sprite_valid(const AevumGfxSprite *sprite)
{
    if (!gfx_signed_half(sprite->x) || !gfx_signed_half(sprite->y) ||
        !gfx_signed_half(sprite->pivot_x) || !gfx_signed_half(sprite->pivot_y) ||
        sprite->tile > 8191u || sprite->width == 0 || sprite->width > 64u ||
        sprite->height == 0 || sprite->height > 64u || sprite->flags > 15u ||
        sprite->priority > 3u || sprite->bank > 15u) {
        return false;
    }
    return !(sprite->flags & AEVUM_GFX_SPRITE_AFFINE) ||
           (gfx_signed_half(sprite->box.x) && gfx_signed_half(sprite->box.y) &&
            sprite->box.width > 0 && sprite->box.width <= 2048u &&
            sprite->box.height > 0 && sprite->box.height <= 2048u);
}

static void sprite_words(const AevumGfxSprite *sprite, uint32_t *words)
{
    words[0] = AEVUM_PACK_XY(sprite->x, sprite->y);
    words[1] = AEVUM_PACK_XY(sprite->pivot_x, sprite->pivot_y);
    words[2] = AEVUM_SPRITE_SIZE(sprite->tile, sprite->width, sprite->height);
    words[3] = sprite->flags | (sprite->priority << 4) | (sprite->bank << 8);
    if (sprite->flags & AEVUM_GFX_SPRITE_AFFINE) {
        words[4] = (uint32_t)sprite->matrix.pa;
        words[5] = (uint32_t)sprite->matrix.pb;
        words[6] = (uint32_t)sprite->matrix.pc;
        words[7] = (uint32_t)sprite->matrix.pd;
        words[8] = AEVUM_PACK_XY(sprite->box.x, sprite->box.y);
        words[9] = AEVUM_BOX_SIZE(sprite->box.width, sprite->box.height);
    }
}

AevumDeviceStatus gfx_scene_sprite(uint32_t index, const AevumGfxSprite *sprite)
{
    if (index >= 128u || !gfx_word_buffer(sprite, sizeof(*sprite))) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumGfxSprite value = *sprite;
    if (!sprite_valid(&value)) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = descriptor_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    uint32_t words[16];

    /* The first four words are always written. Clear the remaining
     * matrix and padding as a single block before packing. */
    if (__builtin_fillw(words + 4, 0, 12)) {
        return AEVUM_DEVICE_REFUSED;
    }
    sprite_words(&value, words);
    if (GFX_V2()) {
        return gfx2_scene_sprite(index, words);
    }
    if (!gfx_state.scene && !gfx_state.detached && program_limit() == 0xF0000000u) {
        uint32_t binding = gfx_state.route | (gfx_state.front ? 256u : 0u) | (index << 9) |
                           (gfx_state.raster << 16) | (gfx_state.mode << 24);
        int32_t route = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SPRITE, (uint32_t)words,
                                      gfx_state.flips, binding);
        if (route < 0) {
            return AEVUM_GFX_REFUSED;
        }
        if (route == 2) {
            return AEVUM_DEVICE_BUSY;
        }
        return route == 1 ? AEVUM_DEVICE_OK : AEVUM_DEVICE_CONFLICT;
    }
    uint32_t enabled = gfx_irq_save();
    status = gfx_scene_guard();
    if (status == AEVUM_DEVICE_OK) {
        volatile uint32_t *target = AEVUM_SPRITE(index);
        if (program_limit() == 0xF0000000u && gfx2_upload_direct((const uint8_t *)words, 64u)) {
            if (__builtin_movew(target, words, 16u)) {
                status = AEVUM_DEVICE_REFUSED;
            }
        } else {
            for (uint32_t i = 0; i < 16u; i++) {
                target[i] = words[i];
            }
        }
    }
    gfx_irq_restore(enabled);
    return status;
}

AevumDeviceStatus gfx_sprites_disable(uint32_t first, uint32_t count)
{
    if (first > 128u || count > 128u - first) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = count ? descriptor_idle() : gfx_scene_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        return gfx2_sprites_disable(first, count);
    }
    for (uint32_t offset = 0; offset < count; offset += GFX_BATCH) {
        uint32_t end = offset + GFX_BATCH;
        if (end > count) {
            end = count;
        }
        uint32_t enabled = gfx_irq_save();
        status = gfx_scene_guard();
        if (status == AEVUM_DEVICE_OK) {
            for (uint32_t i = offset; i < end; i++) {
                AEVUM_SPRITE(first + i)[3] = 0;
            }
        }
        gfx_irq_restore(enabled);
        if (status != AEVUM_DEVICE_OK) {
            break;
        }
    }
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
