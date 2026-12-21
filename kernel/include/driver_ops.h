/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_DRIVER_OPS_H
#define CONS32_DRIVER_OPS_H

/* Driver operations are specified in kernel ABI v19. Only PROBE and the public
 * desktop palette query work without a graphics claim on the graphics driver. */
#define DRIVER_GRAPHICS 1u
#define DRIVER_SOUND 2u
#define DRIVER_SEQUENCER 3u
#define SEQ_REQUEST_STATE 0u /* (handle, 0, 0) */
#define SOUND_REQUEST_NOTE 1u /* (voice, SndVoiceSpec address, 0) */
#define SOUND_REQUEST_STEP 0u /* (voice, frequency, volume | gate << 8) */
#define GFX_REQUEST_PROBE 0u
#define GFX_REQUEST_UPLOAD 1u
#define GFX_REQUEST_RESULT 2u
#define GFX_REQUEST_DOWNLOAD 3u
/* SESSION(task, epoch, check_epoch) returns the device status for a guarded span. */
#define GFX_REQUEST_SESSION 4u
/* PATCH(pairs, count, epoch) takes slot-bank word offsets paired with values. */
#define GFX_REQUEST_PATCH 5u
#define GFX_PATCH_MAX 16u
/* ROUTE(expected_flips, raster | mode << 8, route | front << 8) checks a legacy display binding. */
#define GFX_REQUEST_ROUTE 6u
/* Column operations take (x | y << 8 | rows << 16, cells or value, epoch). */
#define GFX_REQUEST_GLYPH_COLUMN 7u
#define GFX_REQUEST_GLYPH_PAINT 8u
#define GFX_REQUEST_GLYPH_READ 9u
#define GFX_REQUEST_DESKTOP_RGB 10u /* (index, 0, 0) for indices 0 through 15 */
#define GFX_REQUEST_FENCE 11u
#define GFX_REQUEST_SPRITE 12u
#define GFX_REQUEST_GATES 13u
#define GFX_REQUEST_PUSH 14u /* packed rows, descriptor, epoch */
#define GFX_REQUEST_POLL 15u /* stamp, epoch, event and route flags */
#define GFX_REQUEST_TAKE 16u /* stamp, epoch, binding and part */
#define GFX_REQUEST_SUBMIT 17u /* part | flip << 2, epoch, in/out triplet */
#define GFX_REQUEST_GLYPH_ROWS 18u /* position, {source, stride}, epoch */
#define GFX_REQUEST_SETTLE 19u /* sequence, epoch, binding */
#define GFX_REQUEST_RAW 20u /* raster flip, epoch, stamp triplet */
#define GFX_REQUEST_BANK 21u /* source, count:word offset, epoch */
#define GFX_TAKE_SCENE 1u
#define GFX_TAKE_PUBLISHED 2u
#define GFX_POLL_PUBLISHED 1u
#define GFX_POLL_ROUTE 2u
#define GFX_POLL_SLOT 8u
#define GFX_SESSION_SLOT 8u
#define GFX_PUSH_ERROR 256u
#define GFX_PUSH_ROWS 4u

#define DRIVER_INPUT 4u
#define INPUT_REQUEST_IDLE_EDGE 0u

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
