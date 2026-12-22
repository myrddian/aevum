/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_GFX_H
#define AEVUM_GFX_H

#include <aevum_device.h>
#include <aevum_gfx_values.h>

/* LIBGFX.O targets V2. The historical emulator profiles require the
 * compatibility build. Unsupported display planes return FAULT_UNAVAILABLE. */
#define AEVUM_GFX_DEFAULT 0u
#define AEVUM_GFX_BUFFERED_1024 1u
#define AEVUM_GFX_BUFFERED_640 2u
#define AEVUM_GFX_DIRECT_1024 3u
#define AEVUM_GFX_DIRECT_640 4u
#define AEVUM_GFX_TEXT_OVERLAY 1u
#define AEVUM_GFX_HIDDEN 2u

#define AEVUM_GFX_RASTER 0u
#define AEVUM_GFX_TRANSPARENT 256u
/* What a pane session returns for a hardware call it does not take (spec/abi/libgfx-v2.md). */
#define AEVUM_GFX_REFUSED AEVUM_DEVICE_REFUSED
#define AEVUM_GFX_DAMAGE_LIMIT 32u

#define AEVUM_GFX_COPPER_SCENE 0u
#define AEVUM_GFX_COPPER_DISPLAY 1u

#define AEVUM_GFX_SPRITE_ENABLE 1u
#define AEVUM_GFX_SPRITE_AFFINE 2u
#define AEVUM_GFX_SPRITE_HFLIP 4u
#define AEVUM_GFX_SPRITE_VFLIP 8u

#define AEVUM_GFX_WAIT_NONE 0u
#define AEVUM_GFX_WAIT_FRAME 1u
#define AEVUM_GFX_WAIT_BLIT 2u
#define AEVUM_GFX_WAIT_RENDER 3u

typedef struct {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
} AevumGfxRect;

typedef struct {
    int32_t left;
    int32_t right;
    int32_t left_step;
    int32_t right_step;
    int32_t y;
    uint32_t height;
    uint32_t color;
} AevumGfxBand;

typedef struct {
    uint32_t source;
    uint32_t destination;
    int32_t source_x;
    int32_t source_y;
    int32_t destination_x;
    int32_t destination_y;
    uint32_t width;
    uint32_t height;
    uint32_t key;
} AevumGfxBlit;

typedef struct {
    uint32_t wait;
    uint32_t offset;
    uint32_t length;
} AevumGfxProgress;

typedef struct {
    int32_t pa;
    int32_t pb;
    int32_t pc;
    int32_t pd;
} AevumGfxMatrix;

typedef struct {
    uint32_t control;
    uint32_t scroll_x;
    uint32_t scroll_y;
    AevumGfxMatrix matrix;
    int32_t ref_x;
    int32_t ref_y;
} AevumGfxBackground;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t pivot_x;
    int32_t pivot_y;
    uint32_t tile;
    uint32_t width;
    uint32_t height;
    uint32_t flags;
    uint32_t priority;
    uint32_t bank;
    AevumGfxMatrix matrix;
    AevumGfxRect box;
} AevumGfxSprite;

typedef struct {
    uint32_t control;
    int32_t x;
    int32_t y;
    AevumGfxRect clip;
    uint32_t key;
} AevumGfxComposition;

/* The glyph plane (spec/abi/libgfx-v1.md#glyph-plane). Cell 0 is 8 × 16, 1 is 8 × 8 and 2 is
 * 16 × 16. The font base is in glyphs, and the origin is where cell (0, 0) is drawn. */
#define AEVUM_GFX_GLYPH_8X16 0u
#define AEVUM_GFX_GLYPH_8X8 1u
#define AEVUM_GFX_GLYPH_16X16 2u

typedef struct {
    uint32_t enabled;
    uint32_t cell;
    uint32_t font;
    int32_t origin_x;
    int32_t origin_y;
} AevumGfxGlyphs;

AevumDeviceStatus gfx_open(uint32_t mode, uint32_t flags);
AevumDeviceStatus gfx_close(void);
AevumDeviceStatus gfx_present(uint32_t *fence);
AevumDeviceStatus gfx_reveal(void);
AevumDeviceStatus gfx_wait_frame(uint32_t *frame);

AevumDeviceStatus gfx_clip(int32_t x, int32_t y, uint32_t width, uint32_t height);
AevumDeviceStatus gfx_pixel(int32_t x, int32_t y, uint32_t color);
AevumDeviceStatus gfx_hline(int32_t x, int32_t y, uint32_t width, uint32_t color);
AevumDeviceStatus gfx_vline(int32_t x, int32_t y, uint32_t height, uint32_t color);
AevumDeviceStatus gfx_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color);
AevumDeviceStatus gfx_rect(int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t color);
AevumDeviceStatus gfx_fill(int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t color);
AevumDeviceStatus gfx_buffered_bands(const AevumGfxBand *bands, uint32_t count);
AevumDeviceStatus gfx_palette_set(uint32_t index, uint32_t rgb);
AevumDeviceStatus gfx_palette_get(uint32_t index, uint32_t *rgb);

AevumDeviceStatus gfx_tile_upload(uint32_t first, const uint8_t *bytes, uint32_t length);
AevumDeviceStatus gfx_map_upload(uint32_t layer, uint32_t first,
                                  const uint16_t *entries, uint32_t length);
AevumDeviceStatus gfx_scene_palette_set(uint32_t index, uint32_t rgb);
AevumDeviceStatus gfx_scene_palette_get(uint32_t index, uint32_t *rgb);
AevumDeviceStatus gfx_scene_size(uint32_t width, uint32_t height, uint32_t backdrop);
AevumDeviceStatus gfx_scene_background(uint32_t layer, const AevumGfxBackground *background);
AevumDeviceStatus gfx_scene_sprite(uint32_t index, const AevumGfxSprite *sprite);
AevumDeviceStatus gfx_sprites_disable(uint32_t first, uint32_t count);
AevumDeviceStatus gfx_scene_compose(const AevumGfxComposition *composition);
AevumDeviceStatus gfx_scene_submit(uint32_t *fence);
AevumDeviceStatus gfx_scene_poll(uint32_t fence);
AevumDeviceStatus gfx_scene_wait(uint32_t fence);

AevumDeviceStatus gfx_copper_begin(uint32_t domain);
AevumDeviceStatus gfx_copper_move(uint32_t line, uint32_t target, uint32_t value);
AevumDeviceStatus gfx_copper_commit(uint32_t *display_frame);
AevumDeviceStatus gfx_copper_disable(uint32_t domain, uint32_t *display_frame);

int32_t gfx_sin(int32_t turns);
int32_t gfx_cos(int32_t turns);
AevumDeviceStatus gfx_fixed_mul(int32_t a, int32_t b, int32_t *result);
AevumDeviceStatus gfx_matrix_mul(const AevumGfxMatrix *a, const AevumGfxMatrix *b,
                                  AevumGfxMatrix *result);
AevumDeviceStatus gfx_sprite_box(const AevumGfxMatrix *matrix, uint32_t width, uint32_t height,
                                  int32_t pivot_x, int32_t pivot_y, AevumGfxRect *result);

AevumDeviceStatus gfx_bitmap_alloc(uint32_t width, uint32_t height, uint32_t *handle);
AevumDeviceStatus gfx_bitmap_free(uint32_t handle);
AevumDeviceStatus gfx_bitmap_upload(uint32_t handle, const uint8_t *bytes,
                                     uint32_t length, uint32_t stride);
AevumDeviceStatus gfx_blit(const AevumGfxBlit *request);
AevumDeviceStatus gfx_blit_key(const AevumGfxBlit *request);
AevumDeviceStatus gfx_text(int32_t x, int32_t y, const uint8_t *glyphs, uint32_t length,
                            uint32_t color, uint32_t background);
AevumDeviceStatus gfx_font_reload(void);

AevumDeviceStatus gfx_glyphs(const AevumGfxGlyphs *config);
AevumDeviceStatus gfx_glyph_cells(uint32_t x, uint32_t y, const uint32_t *cells, uint32_t count);
/* Copies rows x count cells, row r from cells + r x stride, into the map from (x, y)
 * (spec/abi/libgfx-v2.md#writing-glyph-rows). */
AevumDeviceStatus gfx_glyph_rows(uint32_t x, uint32_t y, const uint32_t *cells, uint32_t stride,
                                  uint32_t count, uint32_t rows);
/* Moves a w x h rectangle of map cells from (sx, sy) to (dx, dy)
 * (spec/abi/libgfx-v2.md#moving-glyph-cells). */
AevumDeviceStatus gfx_glyph_move(uint32_t dx, uint32_t dy, uint32_t sx, uint32_t sy, uint32_t w,
                                  uint32_t h);
AevumDeviceStatus gfx_glyph_load(uint32_t first, const uint8_t *bits, uint32_t bytes);
uint32_t gfx_glyph_cell(uint32_t glyph, uint32_t fg, uint32_t bg, uint32_t transparent);

/* Blitter v2 (spec/abi/libgfx-v1.md#blitter-v2). Logic modes, queue operations and the
 * vertical-blank queue start. A queued entry names its operation with the START value. */
#define AEVUM_GFX_REPLACE 0u
#define AEVUM_GFX_XOR 1u
#define AEVUM_GFX_AND 2u
#define AEVUM_GFX_OR 3u
#define AEVUM_GFX_QUEUE_COPY 1u
#define AEVUM_GFX_QUEUE_FILL 2u
#define AEVUM_GFX_QUEUE_KEY 3u
#define AEVUM_GFX_QUEUE_EXPAND 4u
#define AEVUM_GFX_QUEUE_LINE 5u
#define AEVUM_GFX_QUEUE_LIMIT 256u
#define AEVUM_GFX_AT_VBLANK 1u

/* A raster region (peripherals v11): screen rectangle, framebuffer source and scroll, each
 * 0 to 65,535. A width or height of 0 disables the region. */
typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t w;
    uint32_t h;
    uint32_t source_x;
    uint32_t source_y;
    uint32_t scroll_x;
    uint32_t scroll_y;
} AevumGfxRegion;

AevumDeviceStatus gfx_blit_mode(uint32_t logic);
AevumDeviceStatus gfx_expand(int32_t x, int32_t y, uint32_t handle, uint32_t w, uint32_t h,
                              uint32_t fg, uint32_t bg);
AevumDeviceStatus gfx_queue_begin(void);
AevumDeviceStatus gfx_queue_add(const AevumGfxBlit *blit, uint32_t op);
AevumDeviceStatus gfx_queue_submit(uint32_t flags);
AevumDeviceStatus gfx_region_set(uint32_t index, const AevumGfxRegion *r);

/* Optional one-shot graphics jobs. Prepare copies the input. Start begins device work. */
enum {
    AEVUM_GFX_PREPARED_STAGED,
    AEVUM_GFX_PREPARED_RUNNING,
    AEVUM_GFX_PREPARED_ARMED,
    AEVUM_GFX_PREPARED_DONE,
    AEVUM_GFX_PREPARED_CANCELLED,
    AEVUM_GFX_PREPARED_ERROR
};

typedef struct {
    uint32_t present_control, present_origin, present_clip_origin, present_clip_size, present_key;
    uint32_t glyph_control, glyph_font, glyph_origin;
    uint32_t regions[16][4];
    uint32_t palette[256];
} AevumGfxDisplayBank;

typedef struct {
    uint32_t state, words, error, error_address, published;
} AevumGfxPreparedStatus;

AevumDeviceStatus gfx_tile_upload_prepare(uint32_t first, const uint8_t *bytes,
                                            uint32_t length, uint32_t *job);
AevumDeviceStatus gfx_display_capture(AevumGfxDisplayBank *bank);
AevumDeviceStatus gfx_display_prepare(const AevumGfxDisplayBank *bank, uint32_t target_frame,
                                       uint32_t *job);
AevumDeviceStatus gfx_prepared_start(uint32_t job);
AevumDeviceStatus gfx_prepared_status(uint32_t job, AevumGfxPreparedStatus *out);
AevumDeviceStatus gfx_prepared_wait(uint32_t job, uint32_t timeout_ms, AevumGfxPreparedStatus *out);
AevumDeviceStatus gfx_prepared_close(uint32_t job);

/* A rectangle of bytes from RAM to the raster, route-checked band by band
 * (spec/abi/libgfx-v2.md#copying-ram-to-the-raster). */
AevumDeviceStatus gfx_raster_copy(int32_t x, int32_t y, const uint8_t *source, uint32_t stride,
                                   uint32_t width, uint32_t height);

AevumDeviceStatus gfx_damage_add(const AevumGfxRect *area);
AevumDeviceStatus gfx_damage_read(AevumGfxRect *areas, uint32_t capacity, uint32_t *count,
                                   uint32_t *generation);
AevumDeviceStatus gfx_damage_ack(uint32_t generation);

AevumDeviceStatus gfx_open_begin(uint32_t mode, uint32_t flags);
AevumDeviceStatus gfx_close_begin(void);
AevumDeviceStatus gfx_present_begin(void);
AevumDeviceStatus gfx_wait_frame_begin(void);
AevumDeviceStatus gfx_copper_commit_begin(void);
AevumDeviceStatus gfx_copper_off_begin(uint32_t domain);
AevumDeviceStatus gfx_fill_begin(int32_t x, int32_t y, uint32_t width, uint32_t height,
                                  uint32_t color);
AevumDeviceStatus gfx_rect_begin(int32_t x, int32_t y, uint32_t width, uint32_t height,
                                  uint32_t color);
AevumDeviceStatus gfx_line_begin(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color);
AevumDeviceStatus gfx_bitmap_upload_begin(uint32_t handle, uint32_t length, uint32_t stride);
AevumDeviceStatus gfx_blit_begin(const AevumGfxBlit *request, uint32_t keyed);
AevumDeviceStatus gfx_text_begin(int32_t x, int32_t y, uint32_t length, uint32_t color,
                                  uint32_t background);

AevumDeviceStatus gfx_progress(AevumGfxProgress *progress);
AevumDeviceStatus gfx_step(const uint8_t *slice, uint32_t length, uint32_t *result);
AevumDeviceStatus gfx_cancel(void);


/* LIBGFX v3 (spec/abi/libgfx-v3.md): the bound driver, the frame calls and, under the V2
 * driver only, assets and raw lists. */
#define AEVUM_GFX_DRIVER_V1 1u
#define AEVUM_GFX_DRIVER_V2 2u
#define AEVUM_GFX_FLIP 1u
#define AEVUM_GFX_FRAME_STARTED 1u
#define AEVUM_GFX_FRAME_PUBLISHED 2u
#define AEVUM_GFX_LIST_REPEAT 1u
#define AEVUM_GFX_LIST_FLIP_RASTER 2u
#define AEVUM_GFX_LIST_FLIP_SCENE 4u

/* The driver and the memory sizes in bytes, with the asset heap's free bytes. */
typedef struct {
    uint32_t driver, tram_input, tram_map, tram_output, vram, asset_free, reserved[2];
} AevumGfxCaps;

/* The frame state (0 idle, 1 running, 2 complete), the last fences issued, started and
 * published, the frame's cost and remaining edges, the deferred flag and the last scene's
 * sprite and streaming results. */
typedef struct {
    uint32_t state, issued, started, published, cost, remaining, deferred, sprites_drawn,
        sprites_dropped, samples, streamed, reserved;
} AevumGfxFrame;

AevumDeviceStatus gfx_caps(AevumGfxCaps *out);
AevumDeviceStatus gfx_flush(uint32_t flags, uint32_t *fence);
AevumDeviceStatus gfx_frame_wait(uint32_t fence, uint32_t event, uint32_t timeout_ms);
AevumDeviceStatus gfx_frame_status(AevumGfxFrame *out);
/* V2 buffered owner only. Queue a scene after STARTED, optionally flipping the raster too. */
AevumDeviceStatus gfx_scene_submit_next(uint32_t flags, uint32_t *fence);

AevumDeviceStatus gfx_asset_alloc(uint32_t bytes, uint32_t *asset);
AevumDeviceStatus gfx_asset_free(uint32_t asset);
AevumDeviceStatus gfx_asset_address(uint32_t asset, uint32_t *vram);
AevumDeviceStatus gfx_asset_upload(uint32_t asset, uint32_t offset, const uint8_t *bytes,
                                    uint32_t length, uint32_t *done);
AevumDeviceStatus gfx_list_begin(void);
AevumDeviceStatus gfx_list_words(uint32_t first, const uint32_t *words, uint32_t count);
AevumDeviceStatus gfx_list_slot(uint32_t slot, const uint32_t *words);
AevumDeviceStatus gfx_list_commit(uint32_t flags, uint32_t *fence);
AevumDeviceStatus gfx_list_result(uint32_t *code, uint32_t *index, uint32_t *cost);
AevumDeviceStatus gfx_list_stop(void);
AevumDeviceStatus gfx_list_end(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
