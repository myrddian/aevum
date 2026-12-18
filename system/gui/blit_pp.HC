/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

static I32 ShadowOpen();
static I32 OutputShadows(CoreRect area, Bool moving);

// One pair. TEX.LIN R0,S0 | OUT R0 with U16 selecting the source origin.
static CoreProgram pass;
static CoreBinding read_base, read_done;
static CoreBinding read_snap;
static CoreView base_source, done_source, snap_view;

// Each subview lives through publication. Bound the pool independently
// of the number of lines changed or the number of moves in the session.
// Draw lists' text (dl_text_band.HC) takes subviews only while BAND_COMPOSE
// remain for the frame's composition.
#define BAND_VIEWS 20
#define BAND_COMPOSE 12
class BandView {
    CoreView parent, view;
    CoreRect area;
};

static class BandView parts[BAND_VIEWS];
static I32 part_count;

static I32 SourcePP(CoreResource res, I32 height, CoreView *view, CoreBinding *input)
{
    CoreSurface s = {0, GUI_WIDTH, height, GUI_WIDTH, 8, CORE_INPUT, CORE_MANAGED, 0};
    I32 status = core_view(display, res, &s, view);
    if (!status) {
        status = core_bind(display, pass, input);
    }
    if (!status) {
        status = core_bind_surface(display, *input, 0, *view);
    }
    return status;
}

static I32 StartPP()
{
    U32 code[2] = {0x10000000u, 0x5c000000u};
    memset(parts, 0, sizeof(parts));
    read_snap = 0;
    // CORE keeps programs across epoch loss. Only the bindings expire.
    I32 status = pass ? 0 : core_program(display, CORE_PP_V1, code, 1, &pass);
    if (!status) {
        status = SourcePP(painted, GUI_HEIGHT, &base_source, &read_base);
    }
    if (!status) {
        status = SourcePP(combined, GUI_HEIGHT, &done_source, &read_done);
    }
    return status ? status : ShadowOpen();
}

static I32 BlitPP(CoreView dest, CoreBinding input, CoreRect area, Bool output)
{
    CoreRect screen = {0, 0, GUI_WIDTH, GUI_HEIGHT};
    I32 status = core_begin_bands(&draft, dest, 0);
    if (!status) {
        status = core_draw(&draft, input, screen);
    }
    if (!status && output) {
        status = OutputShadows(area, input == read_snap);
    }
    if (!status) {
        status = core_end_bands(&draft);
    }
    return status;
}

static CoreView BandTarget(CoreView parent, CoreRect area)
{
    if (area.w == GUI_WIDTH && area.h == GUI_HEIGHT) {
        return parent;
    }
    if (part_count >= BAND_VIEWS) {
        failure = CONS32_DEVICE_NO_SPACE;
        return 0;
    }
    class BandView *slot = &parts[part_count++];
    CoreSurface info;
    if (slot->view && slot->parent == parent && !memcmp(&slot->area, &area, sizeof(area))) {
        return slot->view;
    }
    // Releasing a window's texture dropped the subviews of its image along with it.
    if (slot->view && !core_view_info(display, slot->view, &info)) {
        failure = core_drop_view(display, slot->view);
        if (failure) {
            return 0;
        }
    }
    slot->view = 0;
    slot->parent = parent;
    slot->area = area;
    failure = core_subview(display, parent, area, &slot->view);
    return slot->view;
}

static U0 CopyRegion(CoreView dst, CoreRect rect, CoreBinding src, I32 x, I32 y)
{
    if (!failure && rect.w && rect.h) {
        CoreView view = BandTarget(dst, rect);
        // The snapshot is always sampled at its zero origin.
        if (!failure && src != read_snap) {
            failure = core_bind_uniform(display, src, 16, x | (y << 16));
        }
        if (!failure) {
            failure = BlitPP(view, src, rect, dst == raster_page);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
