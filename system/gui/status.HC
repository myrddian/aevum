/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The session's own figures, measured once a second: the frame rate, and on the displays that keep
// the who line the free disk. GUI_STATUS_GET (spec/abi/libgui-v1.md) gives clients the frame rate and
// the screen's size, which only the GUI knows; the About window (system/about) shows them. The tick
// only keeps the second's two counts, so the rate costs nothing until something asks for it.

#define GUI_SECOND_MS 1000

static U32 status_frames;             // frames that showed something new in the last whole second
static U32 status_ms = GUI_SECOND_MS; // and that second's length

// Frames a second over the last whole second, rounded to the nearest.
static U32 StatusRate()
{
    return (status_frames * GUI_SECOND_MS + status_ms / 2) / status_ms;
}

// Once a second: keeps the frames counted over it, and redraws the who line when the rate or the
// free disk changed. The V2 display has no who line, so there the free disk is not read. Returns
// whether the second ended.
static Bool StatusTick(class GuiState *g, U32 *since, U32 *frames)
{
    U32 elapsed = TimeMs() - *since;
    U32 free_kib;

    if (elapsed < GUI_SECOND_MS) {
        return false;
    }
    status_frames = *frames;
    status_ms = elapsed;
    *since += elapsed;
    *frames = 0;
    if (rows_gone) {
        return true;
    }
    free_kib = DiskFree() * 512 / 1024;
    if (StatusRate() != g->fps || free_kib != g->free_kib) {
        g->fps = StatusRate();
        g->free_kib = free_kib;
        g->dirty |= GUI_DIRTY_WHO;
    }
    return true;
}

// GUI_STATUS_GET, which carries nothing: the reply's data is a GuiStatus.
static I32 StatusGet(KMessage *msg)
{
    GuiStatus status;

    if (msg->size != 0) {
        msg->size = 0;
        return KERR_INVALID;
    }
    status.frame_rate = StatusRate();
    status.width = GUI_WIDTH;
    status.height = GUI_HEIGHT;
    memcpy(msg->data, &status, sizeof(status));
    msg->size = sizeof(status);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
