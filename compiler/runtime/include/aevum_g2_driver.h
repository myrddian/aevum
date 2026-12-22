/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_G2_DRIVER_H
#define AEVUM_G2_DRIVER_H

#include <aevum_g2.h>

#define AEVUM_G2_DRIVER_VERSION 1u

/* CORE can rebind a closed managed session for the same task and mode. */
AevumDeviceStatus g2_driver_open(uint32_t mode, uint32_t flags);

/* Packed source rows into a strided range in one allocation. */
AevumDeviceStatus g2_driver_upload_rows(uint32_t asset, uint32_t offset, const uint8_t *bytes,
                                         uint32_t width, uint32_t rows, uint32_t stride, uint32_t *done);

/* Trusted V2 writes in an active raw session. The caller owns every bound,
 * pointer and flag. See spec/abi/libg2-driver-v1.md before using these calls. */
AevumDeviceStatus g2_driver_glyph_rows(uint32_t x, uint32_t y, const uint32_t *cells,
                                        uint32_t stride, uint32_t count, uint32_t rows);
AevumDeviceStatus g2_driver_glyph_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                        uint32_t cell, uint32_t edge);
AevumDeviceStatus g2_driver_glyph_move(uint32_t dx, uint32_t dy, uint32_t sx, uint32_t sy,
                                        uint32_t w, uint32_t h);
AevumDeviceStatus g2_driver_words(uint32_t first, const uint32_t *words, uint32_t count);
AevumDeviceStatus g2_driver_slot(uint32_t slot, const uint32_t *words);
AevumDeviceStatus g2_driver_pp_check(uint32_t caps);
/* Guest edges to observed completion and from there through download. */
void g2_driver_compute_times(uint32_t *job, uint32_t *download);
AevumDeviceStatus g2_driver_job_start(uint32_t *token);
AevumDeviceStatus g2_driver_job_poll(uint32_t token);
/* Bank 0 or 1 selects compact DMA. Bank 2 selects the CPU FIFO reader. */
AevumDeviceStatus g2_driver_job_finish(uint32_t token, uint32_t first, uint32_t bytes,
                                        uint8_t *out, uint32_t bank);
AevumDeviceStatus g2_driver_compute(uint32_t first, uint32_t bytes, uint8_t *out);
AevumDeviceStatus g2_driver_patch(const AevumG2Patch *patches, uint32_t count);
AevumDeviceStatus g2_driver_patch_commit(const AevumG2Patch *patches, uint32_t count,
                                          uint32_t flags, uint32_t *fence, uint32_t *written);
AevumDeviceStatus g2_driver_commit(uint32_t flags, uint32_t *fence);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
