/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_LIBGFX_V2_INTERNAL_H
#define CONS32_LIBGFX_V2_INTERNAL_H

/* The V2 driver's core (spec/abi/libgfx-v3-frames.md), included by internal.h after its types:
 * the layout of the working set, the commit span and the fences. Only the v2_*.c files reach the
 * device, through <cons32_gfx2.h>. */

bool gfx2_target_allowed(void);

#define GFX2_RASTER_STAGING 0x400000u
#define GFX2_BITMAP_BASE 0x500000u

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

/* The fixed VRAM map's display pages: the 1024 raster pair and the scene pair. */
#define GFX2_RASTER_1024_0 0x000000u
#define GFX2_RASTER_1024_1 0x0C0000u
#define GFX2_SCENE_0 0x180000u
#define GFX2_SCENE_1 0x1CB000u
#define GFX2_SCENE_SIZE_RESET 0x01E00280u

/* The 640 raster pair, and the surface word 3 of an 8 bpp VRAM surface with a display role. */
#define GFX2_RASTER_640_0 0x220000u
#define GFX2_RASTER_640_1 0x2E0000u
#define GFX2_FORMAT_1BPP 0u
#define GFX2_FORMAT_8BPP 3u
#define GFX2_ROLE_RASTER_BACK 1u
#define GFX2_ROLE_SCENE_BACK 2u
#define GFX2_ROLE_RASTER_FRONT 3u
#define GFX2_ROLE_SCENE_FRONT 4u
#define GFX2_SURFACE_WORD3(format, role) (0x80000000u | ((uint32_t)(role) << 12) | (format))

/* The transfer commands, and what a part may hold: half of the command and cost caps. */
#define GFX2_OP_COPY 0x33u
#define GFX2_OP_KEY 0x34u
#define GFX2_OP_FILL 0x35u
#define GFX2_OP_EXPAND 0x36u
#define GFX2_OP_LINE 0x37u
#define GFX2_PART_COST 8000000u
#define GFX2_OWNER_SLOTS 63u /* transfer slots 192 to 254, */
#define GFX2_SCENE_SLOTS 160u /* and 32 to 191 while the batch has no scene and no lessee */

/* Sequence numbers wrap: a has reached b when (a - b) mod 2^32 is below 2^31. */
#define GFX2_REACHED(a, b) ((uint32_t)((a) - (b)) < 0x80000000u)

/* The parts of a commit. GFX2_PART_BOTH arms the owner part and the scene part in one span, for
 * a scene that joins the batch's frame: its flip argument has the raster flip in bit 0 and the
 * scene flip in bit 1. */
enum { GFX2_PART_OWNER, GFX2_PART_SCENE, GFX2_PART_BOTH };

/* The session's side of the working set. Stamps and fences are COMMIT_SEQ values. */
typedef struct {
    uint32_t base; /* COMMIT_SEQ when the set was initialised: the session's oldest fence */
    uint32_t issued; /* the newest stamp one of the session's commits carries, */
    uint32_t prior; /* and the one before it */
    uint32_t started; /* the last fence seen started, */
    uint32_t published; /* and the last seen published */
    uint32_t commit_seq; /* COMMIT_SEQ after the session's last COMMIT */
    uint32_t oldest;     /* the third newest stamp */
    uint32_t scene_size; /* SCENE_SIZE for the frame descriptor, written with a scene commit */
    uint32_t part; /* the part of a commit whose window has not been seen to end, */
    bool settling; /* while there is one */
    /* The last submitted scene, for gfx_frame_status. */
    uint32_t sprites_drawn, sprites_dropped, samples, streamed;
    /* An owner batch has used slots 160 to 165 for transfers, so the programs and the uniform
     * block must be written again before the next scene. */
    bool programs_stale;
    /* And slots 32 to 159, so every sprite's descriptor must be written again. */
    bool sprites_stale;
} Gfx2State;

extern Gfx2State gfx2_state;

/* v2_set.c: the layout. gfx2_set_init disarms both gates, writes the trailing JUMPs, END, the
 * frame descriptor and an empty gate record, and restarts the session's fences. gfx2_slot_write
 * stores 16 words with word 3 last. The gate calls are for a commit span: the caller holds
 * interrupts off. */
void gfx2_set_init(uint32_t valid_pairs);
void gfx2_fences_init(void);
void gfx2_owner_reopen(void);
void gfx2_lease_open(void);
void gfx2_lease_close(void);
void gfx2_reclaim_scene(void);
bool gfx2_lease_busy(void);
Cons32DeviceStatus gfx2_owner_slot(bool sleeps);
void gfx2_rowtabs_forget(void);
void gfx2_slot_write(uint32_t slot, const uint32_t *words);
bool gfx2_gate_armed(uint32_t part, uint32_t *stamp);
void gfx2_gate_arm(uint32_t part, uint32_t stamp);
void gfx2_gate_disarm(uint32_t part);
void gfx2_gate_flip(uint32_t part);

/* v2_commit.c: gfx2_commit is the commit span, the wait for its copy window and the PENDING
 * span. It returns CONS32_DEVICE_BUSY, changing nothing, when a window is open and the caller
 * has interrupts off, and CONS32_DEVICE_IO for a refused list, with the part's gate disarmed.
 * gfx2_commit_start is the first span alone and gfx2_commit_settle the second, which returns
 * CONS32_DEVICE_PENDING while the window is open: the pair never sleeps. */
Cons32DeviceStatus gfx2_commit(uint32_t part, uint32_t flip, uint32_t *stamp);
Cons32DeviceStatus gfx2_commit_start(uint32_t part, uint32_t flip, uint32_t *stamp);
Cons32DeviceStatus gfx2_commit_settle(void);

/* v2_fence.c: whether the frame that runs a stamp has started or is published, the waits, and
 * the frame calls under the V2 driver. */
bool gfx2_slot_busy(void);
bool gfx2_start_blocked(uint32_t published);
bool gfx2_started(uint32_t stamp);
bool gfx2_published(uint32_t stamp);
bool gfx2_list_error(uint32_t status, uint32_t stamp);
void gfx2_fences_note(void);
Cons32DeviceStatus gfx2_wait(uint32_t stamp, uint32_t event, uint32_t timeout_ms);
Cons32DeviceStatus gfx2_idle(void);
void gfx2_frame_status(Cons32GfxFrame *out);

/* Yield for a slot when scheduling is possible. Preserve the masked caller's BUSY path. */
#define GFX2_WAIT_HINT()                                                                           \
    (gfx2_state.settling || (__builtin_rdctx(7) != 0 && gfx2_slot_busy()) ? CONS32_GFX_WAIT_NONE   \
                                                                          : CONS32_GFX_WAIT_FRAME)

/* v2_session.c: sessions under the V2 driver. gfx2_open and gfx2_close begin the operation that
 * gfx_step finishes, as gfx_open_begin and gfx_close_begin do, and gfx2_present_begin and
 * gfx2_frame_begin are gfx_present_begin and gfx_wait_frame_begin after their shared checks.
 * gfx2_present is the blocking present. gfx2_route_current is gfx_epoch_current: false once a
 * GRAPHICS_RELEASE or a changed RASTER or MODE has taken the display from the session. */
Cons32DeviceStatus gfx2_open(uint32_t mode);
Cons32DeviceStatus gfx2_close(void);
Cons32DeviceStatus gfx2_present_begin(void);
Cons32DeviceStatus gfx2_present(uint32_t *fence);
Cons32DeviceStatus gfx2_frame_begin(void);
Cons32DeviceStatus gfx2_session_step(void);
bool gfx2_route_current(void);
/* v2_sync.c: the direct session's page sync (ruling F6): what the batch drew on the raster, the
 * box its next owner part copies from the front page first, and a flush's effect on both. */
void gfx2_sync_reset(void);
void gfx2_sync_drawn(const GfxBox *box);
bool gfx2_sync_pending(GfxBox *box);
void gfx2_sync_flushed(bool flipped);

/* One transfer command and its descriptor: the opcode, the surface slots and the descriptor's
 * words 2, 3 and 6 to 9. */
typedef struct {
    uint32_t op, source, destination, src_xy, dst_xy, size, color, mode, end_xy;
} Gfx2Transfer;

typedef struct {
    uint32_t base, size, stride, word3;
} Gfx2SurfaceKey;

/* V2 has no scene lessee. Use pairs of slots 16..31 for temporary copy views.
 * The original transfer slot holds the PP program, keeping pass limits intact. */
#define GFX2_COPY_VIEWS 16u
#define GFX2_COPY_WORDS 10u
typedef struct {
    Gfx2SurfaceKey views[GFX2_COPY_VIEWS];
    uint32_t used;
    uint32_t fill, xy, size, color;
} Gfx2Copies;

bool gfx2_copy_program(Gfx2Copies *copies, const Gfx2SurfaceKey *keys, uint32_t stride,
                       const Gfx2Transfer *t, uint32_t slot, uint32_t *code, uint32_t *list);

/* v2_batch.c: the drawing recorded since the last flush. gfx2_reserve opens the batch, waiting
 * for the earlier flush to start, and makes room for `transfers` commands of `cost` edges in all,
 * flushing a full batch without a flip (ruling F8). Where it would wait and cannot (`sleeps` is
 * false, or interrupts are off) it returns CONS32_DEVICE_BUSY, as it does for more than an empty
 * batch holds, and CONS32_DEVICE_CONFLICT once the display is lost. gfx2_append adds one transfer
 * with its reserved charge. gfx2_record reserves one transfer and appends it.
 * gfx2_surface gives the slot, 3 to 15, of a surface for this batch, and 0 when
 * none is left: the caller flushes with gfx2_flush_full and asks again. gfx2_cost is an upper
 * bound of a transfer's edges, 1 + 32 + 8 x H + 2 x T, and 0 for an empty one; gfx2_charge adds
 * its share of the frame's memory term, and is what gfx2_reserve counts. gfx2_flush closes
 * the batch and commits the owner part; gfx2_flush_step is the same for a step, which never
 * sleeps: CONS32_DEVICE_BUSY asks for another step. */
Cons32DeviceStatus gfx2_reserve(uint32_t transfers, uint32_t cost, bool sleeps);
Cons32DeviceStatus gfx2_record(const Gfx2Transfer *transfer);
void gfx2_append(const Gfx2Transfer *transfer, uint32_t charge);
uint32_t gfx2_surface(const GfxSurface *surface, uint32_t format);
/* gfx2_record_on reserves one transfer and gives its operands their slots in the same batch,
 * then appends it: `source` and `destination` are the surfaces, or NULL for the slot the
 * transfer already carries. A raster surface is a window of the back page, and the whole page is
 * slot 1. gfx2_batch_id tells the open batch from the others, and is 0 while none is open. */
Cons32DeviceStatus gfx2_record_on(Gfx2Transfer *transfer, const GfxSurface *source,
                                  const GfxSurface *destination, bool sleeps);
uint32_t gfx2_batch_id(void);
/* Whether the open batch has a surface at this VRAM address, and whether a flushed batch whose
 * frame is not yet published has, with the fence to wait for. */
bool gfx2_batch_names(uint32_t base);
bool gfx2_flight_names(uint32_t base, uint32_t *stamp);
/* v2_flight.c: the surfaces of the batches whose frames are in flight, at most
 * GFX2_OWNER_SURFACES each. */
void gfx2_flight_note(uint32_t stamp, const uint32_t *bases, uint32_t count);
void gfx2_flight_reset(void);
Cons32DeviceStatus gfx2_flush(uint32_t flags, uint32_t *fence);
Cons32DeviceStatus gfx2_flush_step(uint32_t flags, uint32_t *fence);
Cons32DeviceStatus gfx2_flush_full(bool sleeps);
void gfx2_batch_reset(void);
/* For the scene (v2_scene.c): the transfers the open batch holds, 0 with none open;
 * gfx2_batch_commit, which closes the owner part and commits `part`, GFX2_PART_OWNER or
 * GFX2_PART_BOTH, as a flush does; and gfx2_batch_close, after a commit of the scene part alone,
 * so that the next batch waits for that frame to start. */
uint32_t gfx2_batch_count(void);
Cons32DeviceStatus gfx2_batch_commit(uint32_t part, uint32_t flip, bool step, uint32_t *stamp);
void gfx2_batch_close(void);
/* v2_cost.c: the two figures above, and a descriptor's signed 16-bit field. */
int32_t gfx2_signed_half(uint32_t value);
uint32_t gfx2_cost(const Gfx2Transfer *transfer);
uint32_t gfx2_charge(const Gfx2Transfer *transfer);

/* v2_fill.c: filled drawing. Each is the call after its shared checks and clipping: a fill, a
 * rectangle outline, a rectangle begun for gfx_step, its step, and the buffered bands.
 * gfx2_window is the role-1 window surface of a clip, or slot 1 for the whole page. */
Cons32DeviceStatus gfx2_fill(const GfxBox *clipped, uint32_t color);
Cons32DeviceStatus gfx2_rectangle_begin(uint32_t kind, const GfxBox *original,
                                        const GfxBox *clipped, uint32_t color);
Cons32DeviceStatus gfx2_raster_step(void);
Cons32DeviceStatus gfx2_bands(const Cons32GfxBand *bands, uint32_t count);
GfxSurface gfx2_window_surface(const GfxBox *clip);
uint32_t gfx2_window(const GfxBox *clip);

/* v2_step.c: a drawing call that waits for the batch, as a GFX_DRAW2 operation. The caller sets
 * the job up and gfx2_draw_start runs its first step. The steps below record the call or return
 * CONS32_DEVICE_BUSY, and never sleep. */
Cons32DeviceStatus gfx2_draw_start(void);
Cons32DeviceStatus gfx2_draw_step(void);

/* v2_line.c, v2_blit.c and v2_raster_copy.c: each is the call after its shared checks. */
Cons32DeviceStatus gfx2_line_begin(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color);
Cons32DeviceStatus gfx2_line_step(void);
Cons32DeviceStatus gfx2_blit_begin(const GfxSurface *source, const GfxSurface *destination,
                                   const GfxBox *box, int32_t source_x, int32_t source_y,
                                   bool keyed, uint32_t key);
Cons32DeviceStatus gfx2_blit_step(void);
Cons32DeviceStatus gfx2_expand(const GfxExpand *e, int32_t x, int32_t y, uint32_t w, uint32_t h);
Cons32DeviceStatus gfx2_raster_copy(int32_t x, int32_t y, const uint8_t *source, uint32_t stride,
                                    uint32_t width, uint32_t height);

/* v2_text.c: raster text. gfx2_text_begin is gfx_text_begin after its checks and clipping,
 * gfx2_text_step the session's text step, which takes a glyph and records the string with the
 * last, and gfx2_text_finish the rest of gfx_text, which has every glyph at hand. */
Cons32DeviceStatus gfx2_text_begin(const GfxBox *text, const GfxBox *clipped, uint32_t length,
                                   uint32_t color, uint32_t background);
Cons32DeviceStatus gfx2_text_step(const uint8_t *slice);
Cons32DeviceStatus gfx2_text_finish(const uint8_t *glyphs);

/* v2_upload.c: uploads through the window, in chunks of at most 1,024 bytes. `vram` and `length`
 * are multiples of 4. gfx2_upload sends the range and gives the bytes written. It sleeps while
 * the window is busy (OPEN results 1 and 2) and, for a locked destination (4), until the frame in
 * flight is published; where it cannot sleep it returns CONS32_DEVICE_BUSY. A lock that cannot
 * clear is CONS32_GFX_REFUSED, a bad range (3) CONS32_DEVICE_IO and a refused push
 * CONS32_DEVICE_REFUSED. gfx2_upload_step sends one chunk and never sleeps. gfx2_upload_rows
 * uploads rows `stride` apart in RAM to rows `pitch` apart, zero-padded. gfx2_uploads_drained is
 * OK when no upload is open or draining. gfx2_upload_direct tells bytes a block store can read
 * in place. The gfx2_pack_ calls fill one chunk piece by piece. */
Cons32DeviceStatus gfx2_upload(uint32_t vram, const uint8_t *bytes, uint32_t length,
                               uint32_t *done);
Cons32DeviceStatus gfx2_upload_step(uint32_t vram, const uint8_t *bytes, uint32_t length);
Cons32DeviceStatus gfx2_upload_rows(uint32_t vram, const uint8_t *source, uint32_t stride,
                                    uint32_t width, uint32_t rows, uint32_t pitch);
Cons32DeviceStatus gfx2_uploads_drained(void);
bool gfx2_upload_direct(const uint8_t *bytes, uint32_t length);
void gfx2_pack_begin(uint32_t vram);
uint32_t gfx2_pack_room(void);
void gfx2_pack_add(const uint8_t *bytes, uint32_t count, uint32_t zeros);
Cons32DeviceStatus gfx2_pack_send(bool sleeps);

/* v2_pages.c: the upload locks kept by the library (prototype). gfx2_pages_measure reads the
 * reference mask of the working bank, in the commit span before COMMIT, and gfx2_pages_note
 * records it under the COMMIT's stamp. gfx2_upload_open is every OPEN the library makes, with
 * interrupts off: the device's result, or 4 with no OPEN for a range a live set holds.
 * gfx2_upload_result is that result again. gfx2_pages_probe is for probes only. */
enum {
    GFX2_PAGES_CHECKS,       /* OPENs the library made or predicted */
    GFX2_PAGES_SKIPPED,      /* predicted locked, so not written */
    GFX2_PAGES_MISSED,       /* predicted free, refused by the device with 4 */
    GFX2_PAGES_CONFIRMED,    /* shadow mode: predicted locked, refused with 4 */
    GFX2_PAGES_FALSE_BLOCKS, /* shadow mode: predicted locked, accepted */
    GFX2_PAGES_UNKNOWN,      /* another task's set was live, so the device decided */
    GFX2_PAGES_COMMITS,      /* masks recorded */
    GFX2_PAGE_STATS
};
void gfx2_pages_measure(void);
void gfx2_pages_note(uint32_t stamp);
uint32_t gfx2_upload_open(uint32_t vram, uint32_t bytes);
uint32_t gfx2_upload_result(void);
void gfx2_pages_probe(uint32_t shadow, uint32_t *stats);

/* v2_queue_entry.c: an entry of the queue, as the transfer it will be and the surfaces it names,
 * in 52 bytes: no bitmap or page is wider or taller than 65,535. gfx2_queue_entry makes
 * gfx_queue_add's checks and clipping, and gfx2_queue_record appends the entry to the batch. */
typedef struct {
    uint32_t base;
    uint16_t width, height, stride;
    bool raster;
} Gfx2QueueSurface;

typedef struct {
    Gfx2QueueSurface source, destination;
    uint32_t src_xy, dst_xy, size, color, mode, end_xy;
    uint8_t op;
    bool sourced; /* a COPY, KEY or EXPAND, which has a source surface */
} Gfx2QueueEntry;

bool gfx2_queue_entry(const Cons32GfxBlit *blit, uint32_t op, Gfx2QueueEntry *entry, bool *drawn);
Cons32DeviceStatus gfx2_queue_record(const Gfx2QueueEntry *entry);

/* v2_queue.c: the queue calls after their shared checks. gfx2_queue_feed appends the submitted
 * entries that no batch has yet to the batch just taken, gfx2_queue_pump commits the batch that
 * the driver owes a queue, and neither sleeps. gfx2_queue_drain waits until every entry is in a
 * batch, or returns CONS32_DEVICE_BUSY where it cannot wait: a flush begins with it, so its fence
 * is the last frame of a queue that was spread over several (ruling L6). gfx2_queue_wait is
 * gfx_frame_wait, which pumps first. */
Cons32DeviceStatus gfx2_queue_begin(void);
Cons32DeviceStatus gfx2_queue_add(const Cons32GfxBlit *blit, uint32_t op);
Cons32DeviceStatus gfx2_queue_submit(uint32_t flags);
Cons32DeviceStatus gfx2_queue_feed(void);
bool gfx2_queue_feeding(void);
void gfx2_queue_pump(void);
Cons32DeviceStatus gfx2_queue_drain(bool sleeps);
Cons32DeviceStatus gfx2_queue_wait(uint32_t fence, uint32_t event, uint32_t timeout_ms);
void gfx2_queue_reset(void);

/* v2_stage.c: a word-aligned extent of raster staging for the open batch, or 0 when the batch
 * must be flushed first. */
uint32_t gfx2_stage(uint32_t bytes);
void gfx2_stage_reset(void);

/* v2_bitmap.c: the bitmap heap (ruling L8) and the bitmap calls after their shared checks.
 * gfx2_bitmap_idle is gfx_bitmap_free's wait, for the bitmap at a VRAM address. */
uint32_t gfx2_heap_base(void);
uint32_t gfx2_heap_bytes(void);
Cons32DeviceStatus gfx2_bitmap_idle(uint32_t base);
Cons32DeviceStatus gfx2_bitmap_upload(const uint8_t *bytes);
Cons32DeviceStatus gfx2_bitmap_upload_step(const uint8_t *slice);

#include "v2_scene.h"

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
