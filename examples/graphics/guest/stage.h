/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_DEMO_STAGE_H
#define AEVUM_DEMO_STAGE_H

#include <aevum_gfxcore.h>

/* A small picture in video memory that is shown at twice its size. V2 displays one raster and
 * has no scene layer, so a low-resolution scene is composed here and then doubled onto the back
 * page by the pixel processor, in the same frame. */
typedef struct {
    CoreView target; /* Draw the scene here. */
    CoreBinding twice;
    CoreRect shown;
} DemoStage;

AevumDeviceStatus stage_open(CoreContext ctx, uint32_t width, uint32_t height, DemoStage *stage);

/* Cover all of screen, a view of twice the stage's size. */
AevumDeviceStatus stage_show(CoreFrame *frame, CoreView screen, const DemoStage *stage);

/* Reserve video memory and fill it with art. */
AevumDeviceStatus stage_upload(CoreContext ctx, const void *bytes, uint32_t count, CoreResource *out);

/* Tiles of 8 x 8 pixels at 4 bpp, first counted in tiles from the start of art. */
AevumDeviceStatus stage_tiles(CoreContext ctx, CoreResource art, uint32_t first, uint32_t count,
                               CoreView *out);

/* A whole tile map of 16-bit cells. */
AevumDeviceStatus stage_map(CoreContext ctx, const uint16_t *cells, uint32_t columns, uint32_t rows,
                             CoreView *out);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
