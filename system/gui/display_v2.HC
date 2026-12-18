/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// CORE owns the 1024 display session. On V2 the glyph rows
// are part of the raster draft. Full V2 has a separate hardware plane.
static CoreContext display;
static CoreFrame draft;
static CoreView back, masks;
static CoreResource pixels, icons;
static Bool recording;
static I32 failure;
static Bool CompactDisplay();
// Draw lists record into the draft between frames (draw_gpu.HC). list_only says the open draft
// holds nothing but list commands, and draft_lists that it holds some, so a lost one posts expose.
// list_fence is the newest list draft submitted ahead of its frame, which waits for it.
static Bool list_running, list_only, draft_lists;
static CoreFence list_fence;
static U0 DrawLost(class GuiState *g);
static U0 DrawExpose(class Pane *p);
// The RGB of the palette entries the GUI has loaded for its own colours, the theme's, the sky's and the
// workstation's, which smooth text shades from (smooth_text.HC). The shadow shades are left out:
// the shadow pass darkens only those colours. screen_era counts the loads.
static U32 screen_rgb[256];
static U32 screen_loaded[8];
static U32 screen_era = 1;

static U0 ScreenColours(U32 first, U32 *rgb, U32 count)
{
    if (!failure) {
        failure = core_palette(display, 0, first, rgb, count);
    }
    if (!failure) {
        memcpy(screen_rgb + first, rgb, count * 4);
        for (U32 i = first; i < first + count; i++) {
            screen_loaded[i >> 5] |= 1u << (i & 31);
        }
        screen_era++;
    }
}

#include "staging.HC"
#include "../include/software_font.h"

#include "compact_display.HC"

// G2 has one claim per task. Restore it after a loan, retaining both
// allocations but rebuilding every view and repopulating all display data.
static I32 DisplayOpen(Bool boot)
{
    CoreSurface strip = {0, ICON_SIZE, ICON_SIZE * ICON_BITMAPS, ICON_STRIDE, 1, CORE_VRAM, 0, 0};
    CoreSurface info;
    I32 status = boot ? core_open(CORE_1024, 0, &display) : core_restore(display);

    if (status) {
        return status;
    }
    recording = false;
    failure = 0;
    copy_count = 0;
    list_fence = 0;
    // A retry after rearming lending can still be in the same epoch.
    // Keep live views so repeated attempts cannot exhaust CORE's view pool.
    if (boot || core_view_info(display, back, &info)) {
        image_count = 0;
        status = compact_display ? CompactOpen(boot) : core_backbuffer(display, CORE_RASTER_BACK, &back);
    }
    if (!status && boot) {
        status = core_alloc(display, CORE_VRAM, GUI_WIDTH * GUI_HEIGHT, 0, &pixels);
    }
    if (!status && boot) {
        status = core_alloc(display, CORE_VRAM, strip.height * strip.stride, 0, &icons);
    }
    if (!status && (boot || core_view_info(display, masks, &info))) {
        status = core_view(display, icons, &strip, &masks);
    }
    return status;
}

static U0 ScreenWait()
{
    WaitFrame();
}

static I32 ScreenPlane()
{
    CoreGlyphs glyphs = {1, CORE_GLYPH_8X16, 0, 0, 0};
    if (compact_display) {
        CompactReset();
        return 0;
    }
    return core_glyphs(display, &glyphs);
}

static U0 ScreenPalette(class Theme *t)
{
    if (!failure) {
        compact_present = compact_display;
        if (compact_display) {
            CompactInvalidate();
        }
    }
    ScreenColours(0, t->palette, THEME_COLOURS);
}

// Only obscured text panes need clipping. Their backing rows supply
// the original edge words even when a window cuts a run in half.
static class GuiState *clip_gui;
static I32 clip_start;
static U0 ClipRows(I32 z, I32 x, I32 y, U32 *words, I32 stride, I32 w, I32 h);

static U0 ScreenRows(I32 x, I32 y, U32 *words, I32 stride, I32 count, I32 rows)
{
    if (clip_gui) {
        ClipRows(clip_start, x, y, words, stride, count, rows);
    } else if (!failure) {
        DisplayRows(x, y, words, stride, count, rows);
    }
}

static U0 ScreenCells(I32 x, I32 y, U32 *words, I32 count)
{
    ScreenRows(x, y, words, count, count, 1);
}

static U0 ScreenGlyphFill(I32 x, I32 y, I32 w, I32 h, U32 cell, U32 edge)
{
    CoreRect bounds = {x, y, w, h};
    if (!failure && compact_display) {
        CompactFill(x, y, w, h, cell, edge);
    } else if (!failure) {
        glyph_activity = true;
        failure = core_glyph_fill(display, bounds, cell, edge);
    }
}

static U0 ScreenMove(I32 x, I32 y, I32 sx, I32 sy, I32 w, I32 h)
{
    if (!failure && compact_display) {
        CompactMove(x, y, sx, sy, w, h);
    } else if (!failure) {
        glyph_activity = true;
        failure = core_glyph_move(display, x, y, sx, sy, w, h);
    }
}

static I32 ScreenFont(I32 first, U8 *bits, I32 bytes)
{
    return core_glyph_load(display, first, bits, bytes);
}

static I32 LookBand()
{
    U32 moves[] = {
        CONS32_COPPER_MOVE(0, CONS32_COPPER_GLYPH_CONTROL), 1 | (CORE_GLYPH_16X16 << 1),
        CONS32_COPPER_MOVE(0, CONS32_COPPER_GLYPH_FONT), LOOK_LARGE_FONT,
        CONS32_COPPER_MOVE(GUI_CELL_H, CONS32_COPPER_GLYPH_CONTROL), 1,
        CONS32_COPPER_MOVE(GUI_CELL_H, CONS32_COPPER_GLYPH_FONT), 0
    };
    return core_copper_commit(display, moves, 4);
}

static I32 ScreenDisable()
{
    return compact_display ? 0 : core_copper_disable(display);
}

static Bool ScreenDraft()
{
    if (!failure && !recording) {
        failure = core_begin(display, &draft);
        recording = !failure;
        list_only = true;
        draft_lists = false;
    }
    list_only = list_only && list_running;
    draft_lists = draft_lists || list_running;
    return !failure;
}

static U0 ScreenFill(I32 x, I32 y, I32 w, I32 h, U32 colour)
{
    CoreRect rect = {x, y, w, h};
    if (ScreenDraft()) {
        failure = draw_fill(&draft, back, rect, colour, 0);
    }
}

#define BorderFill ScreenFill

static U0 BorderLine(I32 x, I32 y, I32 right, I32 bottom, U32 colour)
{
    if (ScreenDraft()) {
        failure = draw_line(&draft, back, x, y, right, bottom, colour, 0);
    }
}

static I32 ScreenIcon(I32 i, U8 *bits)
{
    U32 size = ICON_SIZE * ICON_STRIDE;
    return core_upload(display, icons, i * size, bits, size, NULL);
}

static U0 ScreenExpand(I32 i, I32 x, I32 y, U32 fg, U32 bg)
{
    CoreRect src = {0, i * ICON_SIZE, ICON_SIZE, ICON_SIZE};
    CoreInk ink = {fg, bg, 1, 0};
    if (ScreenDraft()) {
        failure = draw_expand(&draft, back, x, y, masks, src, ink);
    }
}

static Bool LookSubmit()
{
    return recording;
}

// Submit the single raster draft before doing independent glyph work.
// Keep all referenced resources pinned up to publication.
static CoreFence pending;

static U0 ScreenSubmit()
{
    if (recording && !failure) {
        CoreFence fence;
        failure = core_submit(&draft, &fence);
        if (!failure) {
            recording = false;
            pending = fence;
        }
    }
}

// Waits for the lists submitted ahead of the frame. A failure there loses what they drew.
static U0 ListWait()
{
    if (list_fence) {
        I32 status = core_wait(display, list_fence, CORE_PUBLISHED, 1000);
        list_fence = 0;
        if (status) {
            failure = failure ? failure : status;
            draft_lists = true;
        }
    }
}

static U0 ScreenPublish(class GuiState *g)
{
    if (pending) {
        I32 status = core_wait(display, pending, CORE_PUBLISHED, 1000);
        pending = 0;
        if (!failure) {
            failure = status;
        }
        g->presented = !failure;
        if (compact_display && g->presented) {
            output_page ^= 1;
        }
    }
    ListWait();
}

static U0 ScreenRecover(class GuiState *g)
{
    if (failure) {
        // Lists submitted ahead may still read the ring: let them finish before it is written again.
        ListWait();
        Bool lists = draft_lists;
        draft_lists = false;
        g->presented = false;
        if (recording) {
            core_discard(&draft);
            recording = false;
        }
        // The type-9 loan event drives session reopen after an epoch change.
        if (failure != CONS32_DEVICE_LOST && failure != CONS32_DEVICE_CONFLICT) {
            LookError("frame", failure);
        }
        failure = 0;
        if (compact_display) {
            CompactInvalidate();
        }
        g->dirty = GUI_DIRTY_ALL;
        if (lists) {
            DrawLost(g);
        }
    }
}

static U0 ScreenFinish(class GuiState *g)
{
    g->presented = false;
    if (compact_display) {
        CompactCompose();
    }
    ScreenSubmit();
    ScreenPublish(g);
    // The packed upload reached scratch VRAM. A discarded draft may
    // never have copied it into the retained client image.
    if (failure && packed_client) {
        packed_client->shared_dirty = true;
    }
    packed_client = NULL;
    ScreenRecover(g);
    part_count = 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
