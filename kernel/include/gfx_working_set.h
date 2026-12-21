/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_GFX_WORKING_SET_H
#define CONS32_GFX_WORKING_SET_H

/* LIBGFX and the graphics driver share the layout of the two gated
 * lists. These are slot and list offsets, not new device registers. */
/* The list bank: a one-word gate before each part, and END in the last word. */
#define GFX2_OWNER_GATE 0u
#define GFX2_OWNER_FIRST 1u
#define GFX2_SCENE_GATE 512u
#define GFX2_SCENE_FIRST 513u
#define GFX2_LIST_END 1023u
#define GFX2_JUMP(target) (0x01000000u | (uint32_t)(target))
#define GFX2_FENCE 0x40000000u

/* The descriptor bank's slots. */
#define GFX2_SLOT_FRAME 0u
#define GFX2_SLOT_RASTER 1u
#define GFX2_SLOT_RASTER_FRONT 2u
#define GFX2_SLOT_OWNER_SURFACES 3u /* to 15 */
#define GFX2_OWNER_SURFACES 13u
#define GFX2_SLOT_SCENE_SURFACES 16u /* to 31 */
#define GFX2_SLOT_SPRITES 32u /* to 159 */
#define GFX2_SLOT_PROGRAMS 160u /* to 164 */
#define GFX2_SLOT_UNIFORMS 165u
#define GFX2_SLOT_SCENE_TRANSFERS 166u /* to 191 */
#define GFX2_SLOT_OWNER_TRANSFERS 192u /* to 254 */
#define GFX2_SLOT_GATES 255u
#define GFX2_SCENE_WRITER 4u /* task that last used the scene stores and TRAM, zero for owner */
#define GFX2_SCENE_AUTHOR 5u /* lessee of an armed scene, zero for owner */
#define GFX2_OWNER_WIDE 6u /* owner batch has borrowed scene transfer slots */
#define GFX2_PREVIOUS_SIZE 7u /* scene size before an armed flip */

/* The frame descriptor: two raster pages, two scene pages, SCENE_SIZE and the flags. */
#define GFX2_FRAME_SCENE_SIZE 4u
#define GFX2_FRAME_FLAGS 5u
#define GFX2_FRAME_RASTER_VALID 0x01u
#define GFX2_FRAME_SCENE_VALID 0x02u
#define GFX2_FRAME_FLIP_RASTER 0x10u
#define GFX2_FRAME_FLIP_SCENE 0x20u

/* Sequence numbers wrap: a has reached b when (a - b) mod 2^32 is below 2^31. */
#define GFX2_REACHED(a, b) ((uint32_t)((a) - (b)) < 0x80000000u)

/* The parts of a commit. GFX2_PART_BOTH arms the owner part and the scene part in one span, for
 * a scene that joins the batch's frame: its flip argument has the raster flip in bit 0 and the
 * scene flip in bit 1. */
enum { GFX2_PART_OWNER, GFX2_PART_SCENE, GFX2_PART_BOTH };

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
