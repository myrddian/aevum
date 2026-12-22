/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "atlas.h"
#include "internal.h"
#include <aevum_g2_driver.h>

/* Classify the whole upload once. A direct upload pushes up to SPAN_CHUNKS chunks, each with its
 * own OPEN and MOVEW, in one ownership and epoch guard; every retry after sleeping guards again. */
#define CHUNK_BYTES AEVUM_GFX2_UPLOAD_CHUNK
#define SPAN_CHUNKS 4u
#define OPEN_RANGE 3u
#define OPEN_LOCKED 4u
#define BUSY_YIELDS 1024u
#define MAX_SIDE 4096u

/* The caller holds the guard. See spec/devices/mmio-v14-upload.md. */
static AevumDeviceStatus push_words(uint32_t vram, const uint8_t *bytes, uint32_t count)
{
    uint32_t result = gfx2_upload_open(vram, count);
    if (result) {
        return result == OPEN_RANGE ? AEVUM_DEVICE_IO : AEVUM_DEVICE_BUSY;
    }
    if (__builtin_movew((volatile uint32_t *)AEVUM_GFX2_UPLOAD_WINDOW, (const uint32_t *)bytes,
                        count / 4u)) {
        *AEVUM_GFX2_UPLOAD_CONTROL = AEVUM_GFX2_UPLOAD_ABORT;
        return AEVUM_DEVICE_REFUSED;
    }
    return AEVUM_DEVICE_OK;
}

/* The wait after a refused OPEN. A lock ends at the latest when the frame in flight is
 * published, so it is waited a frame at a time, at most G2_SETTLE_FRAMES; a list that runs
 * freely, with neither STOP nor ONCE, keeps its lock, and the upload is REFUSED at once. A busy
 * window is yielded. Where the task cannot sleep the upload is BUSY. */
static AevumDeviceStatus refused_wait(uint32_t result, uint32_t control, uint32_t *frames,
                                       uint32_t *yields)
{
    if (__builtin_rdctx(7) == 0) {
        return AEVUM_DEVICE_BUSY;
    }
    if (result != OPEN_LOCKED) {
        if (++*yields > BUSY_YIELDS) {
            return AEVUM_DEVICE_BUSY;
        }
        gfx_wait(AEVUM_GFX_WAIT_NONE);
        return AEVUM_DEVICE_OK;
    }
    if ((control & (AEVUM_GFX2_STOP | AEVUM_GFX2_ONCE)) == 0) {
        return AEVUM_DEVICE_REFUSED;
    }
    if (++*frames > G2_SETTLE_FRAMES) {
        return AEVUM_DEVICE_IO;
    }
    gfx_wait(AEVUM_GFX_WAIT_FRAME);
    return AEVUM_DEVICE_OK;
}

/* Inside the guard: the direct path's next chunks, at most SPAN_CHUNKS. *sent counts each
 * chunk the device accepted, so a busy window or a refusal stops at a chunk boundary. */
static AevumDeviceStatus push_span(uint32_t vram, const uint8_t *bytes, uint32_t length,
                                    uint32_t *sent)
{
    AevumDeviceStatus status = AEVUM_DEVICE_OK;
    for (uint32_t n = 0; n < SPAN_CHUNKS && *sent < length && !status; n++) {
        uint32_t count = length - *sent > CHUNK_BYTES ? CHUNK_BYTES : length - *sent;
        status = push_words(vram + *sent, bytes + *sent, count);
        if (!status) {
            *sent += count;
        }
    }
    return status;
}

/* A protected caller can submit one contiguous chunk or up to four
 * short, equally spaced rows with a single claim and epoch check.
 * Keep probe hooks on the original per-span path. */
static uint32_t push_rows(uint32_t vram, const uint8_t *bytes, uint32_t width,
                          uint32_t rows, uint32_t stride)
{
    if (g2_state.probe || g2_state.probe_before || program_limit() != 0xF0000000u ||
        g2_state.owner != program_task_id()) {
        return 0;
    }
    uint32_t desc[4] = {vram, width, rows, stride};
    int32_t result = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, (uint32_t)bytes,
                                    (uint32_t)desc, g2_state.epoch);
    return result < 0 ? 0 : result;
}

/* Pack outside the guard if the block operation cannot read the source.
 * Snapshot a refusal before restoring interrupts. Only a completed chunk
 * advances the caller's progress, so a handover leaves an exact prefix. */
static AevumDeviceStatus upload(uint32_t vram, const uint8_t *bytes, uint32_t length,
                                 uint32_t *done)
{
    bool direct = gfx2_upload_direct(bytes, length);
    AevumDeviceStatus status = AEVUM_DEVICE_OK;
    uint32_t sent = 0;
    while (sent < length) {
        uint32_t count = length - sent > CHUNK_BYTES ? CHUNK_BYTES : length - sent;
        uint32_t frames = 0, yields = 0;
        if (direct && length <= CHUNK_BYTES) {
            uint32_t pushed = push_rows(vram + sent, bytes + sent, count, 1, count);
            if (pushed & GFX_PUSH_ERROR) {
                status = AEVUM_DEVICE_REFUSED;
                break;
            }
            if (pushed) {
                sent += count;
                continue;
            }
        }
        if (!direct) {
            gfx2_pack_begin(vram + sent);
            gfx2_pack_add(bytes + sent, count, 0);
        }
        for (;;) {
            uint32_t enabled = g2_guard_begin(&status);
            uint32_t before = sent;
            if (!status && direct) {
                status = push_span(vram, bytes, length, &sent);
            } else if (!status && (status = gfx2_pack_send(false)) == AEVUM_DEVICE_OK) {
                sent += count;
            }
            if (status != AEVUM_DEVICE_BUSY) {
                g2_guard_end(enabled);
                break;
            }
            uint32_t result = gfx2_upload_result();
            uint32_t control = *AEVUM_GFX2_CONTROL;
            g2_guard_end(enabled);
            if (sent != before) {
                frames = yields = 0; /* the waits bound a stall, not the upload */
            }
            status = refused_wait(result, control, &frames, &yields);
            if (status || sent == length) {
                break;
            }
        }
        if (status) {
            break;
        }
    }
    if (done) {
        *done = sent;
    }
    return status;
}

/* A refused OPEN leaves the row untouched. Run the normal bounded wait
 * starting at that row, never the rows already consumed by PUSH. */
AevumDeviceStatus g2_upload_rows(uint32_t vram, const uint8_t *bytes, uint32_t width,
                                  uint32_t rows, uint32_t stride, uint32_t *sent)
{
    uint32_t result = push_rows(vram, bytes, width, rows, stride);
    uint32_t done = result & ~GFX_PUSH_ERROR;
    *sent += done * width;
    if (result & GFX_PUSH_ERROR) {
        return AEVUM_DEVICE_REFUSED;
    }
    for (uint32_t i = done; i < rows; i++) {
        AevumDeviceStatus status = upload(vram + i * stride, bytes + i * width, width, NULL);
        if (status != AEVUM_DEVICE_OK) {
            return status;
        }
        *sent += width;
    }
    return AEVUM_DEVICE_OK;
}

/* GFXCORE has a frozen run of packed rows. Validate its entire extent
 * once. A guarded retry can stop mid-run, so always account for the
 * exact byte prefix already transferred, including a partial wide row. */
AevumDeviceStatus g2_driver_upload_rows(uint32_t asset, uint32_t offset, const uint8_t *bytes,
                                         uint32_t width, uint32_t rows, uint32_t stride, uint32_t *done)
{
    AevumDeviceStatus status = g2_access();
    if (status) {
        return status;
    }
    G2Asset *entry = g2_asset_entry(asset);
    if (!entry || !rows || !width || ((width | stride | offset) & 3u) || stride < width ||
        offset > entry->bytes || width > entry->bytes - offset ||
        rows - 1u > (entry->bytes - offset - width) / stride ||
        !g2_byte_buffer(bytes, rows * width) || !g2_word_buffer(done, sizeof(*done))) {
        return AEVUM_DEVICE_INVALID;
    }
    uint32_t sent = 0;
    uint32_t dst = entry->vram + offset;
    while (rows && !status) {
        uint32_t n = rows < GFX_PUSH_ROWS ? rows : GFX_PUSH_ROWS;
        if (width <= CHUNK_BYTES / GFX_PUSH_ROWS) {
            status = g2_upload_rows(dst, bytes + sent, width, n, stride, &sent);
        } else {
            uint32_t partial = 0;
            n = 1;
            status = upload(dst, bytes + sent, width, &partial);
            sent += partial;
        }
        rows -= n;
        dst += n * stride;
    }
    if (sent >= width) {
        entry->lost = false;
    }
    *done = sent;
    return status;
}

/* The session first, then the arguments: a call that returns INVALID has sent nothing. *done
 * is the bytes written, a multiple of 1,024 unless the whole range went. */
AevumDeviceStatus g2_asset_upload(uint32_t asset, uint32_t offset, const uint8_t *bytes,
                                   uint32_t length, uint32_t *done)
{
    AevumDeviceStatus status = g2_access();

    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    G2Asset *entry = g2_asset_entry(asset);
    if (entry == NULL || ((offset | length) & 3u) != 0 || offset > entry->bytes ||
        length > entry->bytes - offset || !g2_byte_buffer(bytes, length) ||
        (done != NULL && !g2_word_buffer(done, sizeof(*done)))) {
        return AEVUM_DEVICE_INVALID;
    }
    status = upload(entry->vram + offset, bytes, length, done);
    if (status == AEVUM_DEVICE_OK && length != 0) {
        entry->lost = false;
    }
    return status;
}

/* Row bytes of a surface, ceil(width x bpp / 8) (spec/graphics/command-list-v1.md#descriptors). */
static uint32_t row_bytes(uint32_t width, uint32_t format)
{
    return format == AEVUM_G2_1BPP ? (width + 7u) / 8u : width;
}

/* No epoch test: a surface description is the program's and stays through LOST. Its extent,
 * (height - 1) x stride + row bytes, lies inside the asset's bytes. */
AevumDeviceStatus g2_asset_surface(uint32_t asset, uint32_t width, uint32_t height,
                                    uint32_t stride, uint32_t format)
{
    if (!g2_state.open || g2_state.owner != TaskId()) {
        return AEVUM_DEVICE_INVALID;
    }
    G2Asset *entry = g2_asset_entry(asset);
    if (entry == NULL || (format != AEVUM_G2_1BPP && format != AEVUM_G2_8BPP) || width == 0 ||
        width > MAX_SIDE || height == 0 || height > MAX_SIDE) {
        return AEVUM_DEVICE_INVALID;
    }
    uint32_t row = row_bytes(width, format);
    if (stride < row || row > entry->bytes ||
        (height > 1u && stride > (entry->bytes - row) / (height - 1u))) {
        return AEVUM_DEVICE_INVALID;
    }
    entry->width = width;
    entry->height = height;
    entry->stride = stride;
    entry->format = format;
    return AEVUM_DEVICE_OK;
}

/* Lost by the mark, or because the epoch has moved on since the session recorded it. */
bool g2_asset_resolve(uint32_t asset, AevumG2Asset *out)
{
    const G2Asset *entry = g2_asset_entry(asset);

    if (entry == NULL) {
        return false;
    }
    out->vram = entry->vram;
    out->bytes = entry->bytes;
    out->width = entry->width;
    out->height = entry->height;
    out->stride = entry->stride;
    out->format = entry->format;
    out->lost = entry->lost || g2_epoch_now() != g2_state.epoch ? 1u : 0u;
    return true;
}

/* No epoch test, so a program that got LOST can ask which assets to upload again. */
AevumDeviceStatus g2_asset_info(uint32_t asset, AevumG2Asset *out)
{
    if (!g2_state.open || g2_state.owner != TaskId()) {
        return AEVUM_DEVICE_INVALID;
    }
    if (!g2_word_buffer(out, sizeof(*out)) || !g2_asset_resolve(asset, out)) {
        return AEVUM_DEVICE_INVALID;
    }
    return AEVUM_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
