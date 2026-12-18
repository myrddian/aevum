/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The batches of dl_text.HC as GPU work. TextFlush writes a batch's map entries and queues it in the
// ring as one band; the ring's drain uploads the map rows into its pool allocation, then records each
// band in list order. A band's output starts undefined and is stored whole, so its first draw copies
// the texture's own pixels through an input view of it, and the tile draws key out the blank entries
// around the runs. The checks below keep a band from starting in a draft too full to finish it: a
// draft holds 1,024 list words, 223 descriptor slots, 31 surfaces and 16M of cost (LIBGFXCORE's
// storage.h), and a band that ran out of room once open would store an output it never drew.

#define TEXT_ROOM_WORDS (1024 - 96)
#define TEXT_ROOM_SLOTS (223 - 24)
#define TEXT_ROOM_SURFACES (31 - 6)
#define TEXT_ROOM_COST 12000000

static CoreResource text_maps[RING_POOL];
static CoreView text_map_views[RING_POOL];
// The tile program on the classic and on the smooth atlas, and the pass that copies the backdrop.
static CoreBinding list_text, list_smooth, list_base;
static CoreView text_bound_map, text_bound_input;
static U8 text_bound_remap[256];
static Bool text_remap_set;

// When the display opens: the bindings for lists, which have no map or input view until a drain.
static I32 TextOpen()
{
    I32 status;
    text_bound_map = 0;
    text_bound_input = 0;
    text_remap_set = false;
    if ((status = core_bind(display, tile_prog, &list_text)) ||
        (status = core_bind_surface(display, list_text, 0, font_src)) ||
        (status = core_bind_uniform(display, list_text, 17, 0xa0)) ||
        (status = core_bind(display, tile_prog, &list_smooth)) ||
        (status = core_bind_surface(display, list_smooth, 0, smooth_src)) ||
        (status = core_bind_uniform(display, list_smooth, 17, 0xa0))) {
        return status;
    }
    return core_bind(display, pass, &list_base);
}

static U0 TextClear()
{
    text_line_count = 0;
    memset(text_box, 0, sizeof(text_box));
    text_run_count = 0;
    text_group_count = 0;
    text_used = 0;
}

// The run's two rows of entries. A half outside its group's rows goes to text_spare.
static U0 TextEntries(class TextRun *r, class TextGroup *g, I32 row)
{
    U32 *c = r->c;
    U32 *w = c + 4;
    I32 x = c[1];
    I32 first = (r->v[0] - x) >> 3;
    I32 end = (r->v[2] - x + 7) >> 3;
    I32 top = row + ((I32)c[2] - g->y) / 8;
    I32 column = (x + 8 * first - g->x) / 8;
    U16 *upper = top >= row ? text_map + top * TEXT_MAP_W + column : text_spare;
    U16 *lower = top + 1 < row + g->h ? text_map + (top + 1) * TEXT_MAP_W + column : text_spare + TEXT_MAP_W;

    for (I32 i = first; i < end; i++) {
        U32 pair = w[i >> 1] >> ((i & 1) << 4);
        U32 tile = (pair & 255) << 1 | (pair & 0xF00) << 4;
        *upper++ = tile;
        *lower++ = tile + 1;
    }
}

// Lays out the batch's groups in the map, draws its runs' entries there and queues it in the ring.
static U0 TextFlush()
{
    if (!text_run_count) {
        return;
    }
    I32 rows = TextRowsUsed();
    if (text_rows + rows > TEXT_MAP_ROWS || text_band_count == TEXT_BANDS ||
        text_draw_count + text_group_count > TEXT_DRAWS || ring_count == RING_OPS) {
        RingDrain(text_pane->image);
    }
    I32 b = text_band_count++;
    I32 at[TEXT_GROUPS];
    I32 band[4];
    memset(band, 0, sizeof(band));
    text_bands[b].first = text_draw_count;
    text_bands[b].count = text_group_count;
    for (I32 i = 0; i < text_group_count; i++) {
        class TextGroup *g = &text_groups[i];
        class TextDraw *d = &text_draws[text_draw_count++];
        CoreRect area = {g->box[0], g->box[1], g->box[2] - g->box[0], g->box[3] - g->box[1]};
        U32 blank = TEXT_BLANK | TEXT_BLANK << 16;
        d->area = area;
        d->x = g->x;
        d->smooth = (g->key & 128) != 0;
        d->y = g->y - 8 * text_rows;
        at[i] = text_rows;
        for (I32 y = 0; y < g->h; y++) {
            __builtin_fillw((U32 *)(text_map + (text_rows + y) * TEXT_MAP_W), blank, (g->w + 1) >> 1);
        }
        text_rows += g->h;
        BoxJoin(band, g->box);
    }
    for (I32 i = 0; i < text_run_count; i++) {
        class TextRun *r = &text_runs[i];
        TextEntries(r, &text_groups[r->group], at[r->group]);
    }
    for (I32 k = 0; k < DL_STYLES; k++) {
        if (text_smooth & 1u << k) {
            memcpy(text_remaps[b] + k * 16, text_ramp[k], 16);
        } else {
            text_remaps[b][k * 16 + 1] = text_fg[k];
            text_remaps[b][k * 16 + 2] = text_bg[k];
        }
    }
    CoreRect area = {band[0], band[1], band[2] - band[0], band[3] - band[1]};
    text_bands[b].area = area;
    RingQueue(GPU_TEXT, 0, 0, area, b, false);
    TextClear();
}

static Bool TextStaged()
{
    return text_rows != 0;
}

// After a drain: the map and the bands are free again.
static U0 TextDone()
{
    text_rows = 0;
    text_band_count = 0;
    text_draw_count = 0;
}

// The map rows into the pool allocation the drain uses, as the tile program's map.
static U0 TextUpload(I32 slot)
{
    CoreSurface s = {0, 2 * TEXT_MAP_W, TEXT_MAP_ROWS, 2 * TEXT_MAP_W, 8, CORE_MAP, CORE_MANAGED, 0};
    CoreSurface info;

    if (!failure && !text_maps[slot]) {
        failure = core_alloc(display, CORE_VRAM, sizeof(text_map), 0, &text_maps[slot]);
    }
    if (!failure && (!text_map_views[slot] || core_view_info(display, text_map_views[slot], &info))) {
        failure = core_view(display, text_maps[slot], &s, &text_map_views[slot]);
    }
    if (!failure) {
        failure = core_upload(display, text_maps[slot], 0, (U8 *)text_map, text_rows * 2 * TEXT_MAP_W, NULL);
    }
    if (!failure && text_bound_map != text_map_views[slot]) {
        failure = core_bind_surface(display, list_text, 1, text_map_views[slot]);
        if (!failure) {
            failure = core_bind_surface(display, list_smooth, 1, text_map_views[slot]);
        }
        text_bound_map = failure ? 0 : text_map_views[slot];
    }
}

// The pass's source: an input view of the pane's texture, made again when the texture changes.
static U0 TextBackdrop(class Pane *p)
{
    CoreSurface s = {0, p->surface_w, p->surface_h, p->surface_w, 8, CORE_INPUT, CORE_MANAGED, 0};
    CoreSurface info;

    if (!p->text_input || p->text_source != p->texture || core_view_info(display, p->text_input, &info)) {
        failure = core_view(display, p->texture, &s, &p->text_input);
        p->text_source = p->texture;
    }
    if (!failure && text_bound_input != p->text_input) {
        failure = core_bind_surface(display, list_base, 0, p->text_input);
        text_bound_input = failure ? 0 : p->text_input;
    }
}

// Whether the open draft has room for a band, its backdrop and a few draws.
static Bool TextRoom()
{
    CoreMeasure m;
    return !core_measure(&draft, &m) && m.list_words < TEXT_ROOM_WORDS && m.data_slots < TEXT_ROOM_SLOTS &&
           m.surface_slots < TEXT_ROOM_SURFACES && m.cost < TEXT_ROOM_COST;
}

// Opens a band on dest, which is full's size, with the image's pixels from (x, y) on as its backdrop.
static Bool TextStart(CoreView dest, CoreRect full, I32 x, I32 y)
{
    if (ScreenDraft() && !TextRoom()) {
        GpuFlush();
    }
    if (!ScreenDraft()) {
        return false;
    }
    if ((failure = core_begin_bands(&draft, dest, 0)) ||
        (failure = core_bind_uniform(display, list_base, 16, x | y << 16)) ||
        (failure = core_draw(&draft, list_base, full))) {
        return false;
    }
    return true;
}

// The band's draws on dest, whose top left is (x, y) in the image. A draft that fills up is ended
// and submitted, and the rest go in a band of a new one.
static U0 TextRecord(class TextBand *b, CoreView dest, CoreRect full, I32 x, I32 y)
{
    I32 at = b->first;
    I32 end = b->first + b->count;

    while (at < end && TextStart(dest, full, x, y)) {
        I32 started = at;
        while (at < end) {
            class TextDraw *d = &text_draws[at];
            CoreRect area = {d->area.x - x, d->area.y - y, d->area.w, d->area.h};
            U32 scroll = ((x - d->x) & 1023) | ((y - d->y) & 1023) << 16;
            CoreBinding tiles = d->smooth ? list_smooth : list_text;
            I32 status = core_bind_uniform(display, tiles, 16, scroll);
            status = status ? status : core_draw(&draft, tiles, area);
            if (status == CONS32_DEVICE_NO_SPACE && at > started) {
                break;
            }
            failure = status;
            if (failure) {
                return;
            }
            at++;
        }
        failure = core_end_bands(&draft);
        if (at < end) {
            GpuFlush();
        }
    }
}

// Records the queued band o into image. Its target is a subview of the band's area while the frame's
// pool has more than the compositor needs, and the whole image otherwise.
static U0 TextEmit(class RingOp *o, CoreView image)
{
    class TextBand *b = &text_bands[o->value];
    U8 *remap = text_remaps[o->value];
    CoreView dest = image;
    CoreRect full = {0, 0, text_pane->surface_w, text_pane->surface_h};
    I32 x = 0;
    I32 y = 0;

    TextBackdrop(text_pane);
    if (!failure && (!text_remap_set || memcmp(text_bound_remap, remap, sizeof(text_bound_remap)))) {
        failure = core_bind_remap(display, list_text, 0, remap);
        if (!failure) {
            failure = core_bind_remap(display, list_smooth, 0, remap);
        }
        memcpy(text_bound_remap, remap, sizeof(text_bound_remap));
        text_remap_set = !failure;
    }
    if (!failure && part_count < BAND_VIEWS - BAND_COMPOSE) {
        dest = BandTarget(image, b->area);
        full.w = b->area.w;
        full.h = b->area.h;
        x = b->area.x;
        y = b->area.y;
    }
    if (!failure) {
        TextRecord(b, dest, full, x, y);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
