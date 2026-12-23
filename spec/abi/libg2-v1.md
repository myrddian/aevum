<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBG2 guest ABI, version 1

**Status:** Implemented, 2026-12-12 (plan Task 14). The contract of the V2 graphics library of
[ADR 0038 §10 and §11](../../archive/adr/0038-graphics-v2-contract.md), taken from the API
sections of [its design](../../archive/designs/2026-12-11-v2-library-design.md), which holds the rulings V1 to V16 that the text
names. The [implementation plan](../../archive/plans/2026-12-11-graphics-v2-library.md)
builds it task by task: so far `g2_open`, `g2_close` and `g2_caps` (Task 2), and
`g2_frame_wait`, `g2_frame_status` and the owner part that `g2_submit` will write (Task 3), and
the palette and display calls (Task 4), the assets (Task 5), raw list mode (Task 6) and the
draw list with a single-pass `g2_submit` and `g2_list_init` (Task 7A), its passes, incremental
writes, `g2_list_measure` and the submit flags (Task 7B), the release and debug builds (Task 7C),
and text commands with the atlas, `g2_text_atlas` and `g2_font_reload` (Task 8). The header
declares every call of this page.

## V2 hardware

The default, debug and driver objects target the [V2 hardware](../devices/mister-compact-v2.md).
V2 has one indexed raster pair and palette Copper. Hardware overlay, glyph,
scene and region operations are unavailable. Use raster text and PP draws.
The [copy policy](libgfx-v3-frames.md#v2-bitmap-copies) applies to draw lists. Raw commands are
explicit. The historical device behavior below applies to the compatibility build on the obsolete
`--graphics emulator_2` profile. See [ADR 0063](../../archive/adr/0063-v2-graphics-sdk.md).

## Names and build

Include `aevum_g2.h` in C and pass `build/libg2.o` as an explicit linker input with the normal
libc input, or `build/libg2-debug.o` for the [debug build](#release-and-debug-builds). The V2
system image (`build/system-v2.img`) installs them at `/SYS/LIB/LIBG2.O` and
`/SYS/LIB/LIBG2D.O`; every system disk carries the header at `/SYS/INCLUDE/aevum_g2.h`. See
[ELF objects](elf-v1.md#program-and-library-objects) and the [C calling convention](c-calling-v1.md).

- The calls are named `g2_`, the types `AevumG2` and the constants `AEVUM_G2_`. The library
  exports the `g2_` calls and nothing else.
- Use one graphics library per claim. A launcher may link LIBGFX alongside one G2
  implementation for separate claims under [ADR 0047](../../archive/adr/0047-graphics-sessions.md).
  `g2_open` returns `AEVUM_DEVICE_BUSY` if the task already owns graphics.
- LIBG2 is built from `system/libg2/` and a subset of LIBGFX's V2 driver objects
  (`v2_set.o`, `v2_commit.o`, `v2_fence.o`, `v2_upload.o`, `v2_cost.o`, `v2_flight.o`,
  `v2_copy.o` and `target.o`) as LIBGFX
  builds them. `system/libg2/host.c` defines the seven names those objects take from the rest of
  LIBGFX (design ruling V10), so LIBGFX's object is built exactly as before.
- Calls return a `AevumDeviceStatus` and take 32-bit scalars and word-aligned records in RAM.

## Kernel ABI v9

The library requires the four exports of [kernel ABI v9](kernel-v9.md#exports), which `g2_open`
finds with `SymLookup`, so a program built with the library still loads on an older kernel:
there `g2_open` returns `AEVUM_DEVICE_FAULT_UNAVAILABLE`. Ownership is `GraphicsOwned`, the epoch
`GraphicsEpoch`, the open calls `GraphicsRestores(1)` after its claim so the hold key holds the
program rather than ending it, and `g2_close` calls `GraphicsRestores(0)`, since the claim stays
the task's but no session handles LOST any more. Infinite publication waits sample
FRAME_PUBLISHED and use `GraphicsWait`. Finite publication waits sleep one blank at a
time. Slot waits yield. STARTED waits can sleep on a full presentation latch.
Timeouts count elapsed refreshes.
A `g2_restore` that fails leaves the session LOST: it marks the assets
lost and the text commands changed first and records the epoch only once it succeeds. Plan rulings N5 and
N6, the interim rules before these exports, ended with plan Task 14.

## Records

| Record | Words | Fields |
| --- | ---: | --- |
| `AevumG2Caps` | 8 | `version` (1), `tram_input`, `tram_map`, `tram_output`, `vram`, `asset_free`, `pass_transfers` (223), `epoch` |
| `AevumG2Frame` | 14 | `state`, `issued`, `started`, `published`, `cost`, `remaining`, `deferred`; of the last submit `passes`, `commands`, `transfers`, `submit_cost`, `text_bytes`, `bank_words`; `reserved` |
| `AevumG2Present` | 5 | `control`, `origin`, `clip_origin`, `clip_size`, `key`: the presentation registers |
| `AevumG2Region` | 8 | As LIBGFX's `AevumGfxRegion` |
| `AevumG2Glyphs` | 5 | As LIBGFX's `AevumGfxGlyphs` |
| `AevumG2Asset` | 7 | `vram`, `bytes`, `width`, `height`, `stride`, `format`, `lost` |
| `AevumG2Measure` | 4 | `passes`, `commands`, `transfers`, `cost` |
| `AevumG2Cmd` | 10 | 40 bytes; see [the draw list](#the-draw-list) |
| `AevumG2Patch` | 3 | `slot`, `word`, `value`, each a `uint32_t` |
| `AevumG2List` | 5 | `first` and four library words |

Constants: `AEVUM_G2_1024` 0 and `AEVUM_G2_640` 1; the display flags `AEVUM_G2_TEXT_OVERLAY` 1
and `AEVUM_G2_HIDDEN` 2; the open flag `AEVUM_G2_TRUECOLOUR` 4; the submit flags `FLIP` 1,
`WAIT` 2, `NOWAIT` 4 and `REBUILD` 8; the
events `STARTED` 1 and `PUBLISHED` 2; `AEVUM_G2_FRONT` `FFFFFFFF`; the ops `CLIP` 1, `FILL` 2,
`COPY` 3, `KEY` 4, `EXPAND` 5, `LINE` 6 and `TEXT` 7, with `AEVUM_G2_HIDE` `80` in `mode` and
`AEVUM_G2_OPAQUE` `10000` in an expand's colour; `AEVUM_G2_ASSET_PAGE` 1; the surface formats
`AEVUM_G2_1BPP` 1 and `AEVUM_G2_8BPP` 8; the palettes `AEVUM_G2_PALETTE_RASTER` 0 and
`AEVUM_G2_PALETTE_SCENE` 1; and the raw commit flags `RAW_REPEAT` 1, `RAW_FLIP_RASTER` 2 and
`RAW_FLIP_SCENE` 4.

## The model

- **Immediate.** The library keeps no picture. Every frame the program submits a
  [draw list](#the-draw-list), and the library turns it into one device frame that draws on the
  raster back page and flips. The back page holds an older frame when a frame begins, so a draw
  list draws everything it shows.
- **One drawing path** (*ruling V1*). The draw list is the only way to raster in normal mode.
  There is no call-at-a-time drawing as in LIBGFX. [Raw list mode](#raw-list-mode) is the
  escape to the device's own interface.
- **Always double-buffered.** There is no direct session. Partial frames are never visible.
- **Pipelined, one deep** (*ruling V2*). A frame may be committed while the one before it runs.
  Under
  [two-slot dispatch](../devices/mmio-v14.md#dispatch-and-presentation) the producer
  waits for a writable slot. A queued commit retains its slot until consumed or rejected.
- **Run once.** Every commit uses ONCE with the commit span of the
  [frame builder](libgfx-v3-frames.md#committing-a-frame), so no list runs
  twice. Between frames the device is stopped and the last published picture stays.
- **The working-set layout is kept.** The library writes the owner part of the working set
  with the gates, the gate record and the commit span of the frame builder's rulings F2 and F3,
  and uses the scene transfer slots as an owner with no scene does. It has no scene lessee in
  this design (*ruling V14*): a `LIBG2` program must not call `SceneLease`, and `g2_submit` and
  `g2_raw_begin` return BUSY while `SceneLessee()` is not 0. The layout is kept so that a
  V2-native lessee can be added later without moving anything.

## Status values

Every call returns a `AevumDeviceStatus`. One value is new, in `<aevum_device.h>`:

| Status | Value | Meaning |
| --- | ---: | --- |
| `AEVUM_DEVICE_LOST` | -35 | The graphics epoch changed since the session last held the device. Uploaded resources are gone. See [Holds and the epoch](#holds-and-the-epoch) |

The others keep their meanings: OK, PENDING, NO_SPACE, INVALID, IO (a library fault: the device
refused a list the library built), BUSY (the call would have to wait and cannot, or must not),
CONFLICT (another task has the screen), REFUSED (a lock that cannot clear, or from `g2_submit`
a list the device refused: [release and debug builds](#release-and-debug-builds)) and
FAULT_UNAVAILABLE (unsupported profile).

**Interrupts off** (the design's owner decision 5). A call that would have to wait for a vertical blank or a
publication returns `AEVUM_DEVICE_BUSY` and changes nothing it does not state. A commit's copy
window, 5,120 edges, is the one wait that is polled to its end, as the shared commit span does
today, because it is bounded and short. `g2_close` with interrupts off returns BUSY while a
committed frame is unpublished, and closes nothing.

## Sessions

| Call | Result |
| --- | --- |
| `g2_open(uint32_t mode, uint32_t flags)` | Opens the session; OK, FAULT_UNAVAILABLE, BUSY, INVALID |
| `g2_close(void)` | Waits for the last committed frame's publication and restores the display controls; the task retains the claim until exit or explicit loan return |
| `g2_caps(AevumG2Caps *out)` | Reports the machine and the session |
| `g2_restore(void)` | Acknowledges `LOST` and re-establishes the session on the device |

- **`g2_open`.** `mode` is `AEVUM_G2_1024` (0) or `AEVUM_G2_640` (1). `flags` are the display
  flags of LIBGFX v1's `gfx_open`, with the same values, since MODE is a kept register: 0,
  `AEVUM_G2_TEXT_OVERLAY` or `AEVUM_G2_HIDDEN`, in the 640 mode only. Any other value, both
  flags (3) included, and any flag in the 1024 mode return INVALID, as LIBGFX v1's do.
  `AEVUM_G2_TRUECOLOUR` (4) may be added in either mode for the [true-colour](#true-colour)
  raster; without PP_CAPS bit 5 on a compact device it returns FAULT_UNAVAILABLE.
  1. The SDK checks IRQ enable bit 8 before reading SYSTEM_FEATURES, then requires
     SYSTEM_FEATURES equal to 24 and STATUS bit 10. Other machines return
     `AEVUM_DEVICE_FAULT_UNAVAILABLE` before any graphics claim. The compatibility object
     `build/compat/libg2.o` accepts V2 and the obsolete `emulator_2` profile and refuses the
     obsolete `emulator_1` profile.
  2. It returns BUSY if a G2 session is open, interrupts are off or the task already owns
     graphics (`GraphicsOwned()` is 1). This includes a claim taken by LIBGFX.
     Otherwise it takes the kernel claim with `GraphicsAcquire`, as LIBGFX v1 does, and declares
     itself with `GraphicsRestores(1)` ([the kernel](../../archive/designs/2026-12-11-v2-library-design.md#the-kernel-stage-8-for-v2)). A hold key
     pressed between those two calls ends the program, as it ends any borrower that has not
     declared itself. That window of a few hundred edges is accepted.
  3. It writes GRAPHICS_RELEASE, waits for the frame state IDLE, sets RASTER, turns the
     presentation and the glyph plane off, resets the region table as LIBGFX v1's open does
     (region 0 the whole 1024 × 768 screen, the others off), initialises the working set and
     publishes one empty frame with only the mode's raster pair valid. The fixed scene page
     addresses remain reserved. A raw commit marks the scene pair valid when an enabled surface
     in slots 1 to 31 names the scene front or back, or the commit requests a scene flip.
     A scene lessee also enables the pair on its flip. G2 records the graphics epoch.
- **`g2_close`** cannot cancel a committed frame. It waits for it, for at most 64 vertical
  blanks, then writes GRAPHICS_RELEASE, turns the glyph plane off, resets the region table and
  restores the display controls in a guarded span that tests ownership alone. While its screen is
  lent away it writes nothing to the device and only ends the session's state. Assets are not
  freed one by one: the heap is the session's and ends with it.
- **`AevumG2Caps`** is eight words: the library version (1), TRAM_INPUT_SIZE, TRAM_MAP_SIZE,
  TRAM_OUTPUT_SIZE, VRAM_SIZE, the bytes free in the asset heap, the transfers one pass holds
  (223) and the session's epoch.
- **One G2 session per claim.** Closing the session leaves the claim in place. While the task
  holds it, another `g2_open` returns BUSY. A borrower may close and then explicitly return
  the loan with [`GraphicsReturn`](kernel-v11.md). Its next open requires a new acquisition.
  Old resources and fences expire with the session. Standalone claims last until task exit.
  [CORE's managed rebind](libg2-driver-v1.md#ownership) uses a separate driver call.

## Frames, fences and waits

| Call | Result |
| --- | --- |
| `g2_submit(AevumG2List *list, uint32_t flags, uint32_t *fence)` | Draws the list as one frame and returns its fence |
| `g2_frame_wait(uint32_t fence, uint32_t event, uint32_t timeout_ms)` | Waits for `AEVUM_G2_STARTED` (1) or `AEVUM_G2_PUBLISHED` (2) of a fence |
| `g2_frame_status(AevumG2Frame *out)` | Reports the frame in flight and the last submit |

**`g2_submit`.** Flags: `AEVUM_G2_FLIP` (1) presents the raster; `AEVUM_G2_WAIT` (2) returns
only at publication; `AEVUM_G2_NOWAIT` (4) returns BUSY where the call would sleep, as with
interrupts off; `AEVUM_G2_REBUILD` (8) writes every word of the owner part
([incremental writes](#incremental-writes)). `AEVUM_G2_WAIT` with `AEVUM_G2_NOWAIT`, or with
interrupts off, returns BUSY before anything is written, since the wait for the publication
would have to sleep. The steps:

1. **The epoch test.** CONFLICT while another task has the screen, LOST after it came back.
2. **The slot.** It waits until the session's previous commit has started
   ([how the library waits](#how-the-library-waits)).
3. **Text.** It uploads the glyph images of changed text commands
   ([text](#text-commands)).
4. **The owner part.** It writes the list words and descriptors that differ from the last
   submit's ([incremental writes](#incremental-writes)).
5. **The commit span**: STOP and ONCE, COMMIT, the copy window, and STOP cleared on an observed
   PENDING. The fence is the commit's stamp. The call does not return with the PENDING span
   open: it yields through the copy window and finishes the span first.

Steps 3 to 5 write the device only in [guarded spans](#guarded-spans).

A draw list that needs more than one device frame is drawn in [passes](#passes), and the fence
is the last pass's.

**What BUSY means here.** Nothing was committed and the list is unchanged. Text images already
uploaded stay uploaded, which is harmless: the next submit finds them current.

**`g2_frame_wait`** returns OK when the event has happened, PENDING on a timeout or an
unsatisfied poll (timeout 0), CONFLICT when a GRAPHICS_RELEASE discarded the commit, LOST when
the epoch changed, and INVALID for a fence the session did not issue. The timeout is LIBGFX
v3's: 0, 1 to `0x7fffffff` milliseconds, or `0xffffffff`.

- *Started* means the commit was latched. The next `g2_submit` will not wait.
  A blocking wait samples FRAME_PUBLISHED, then FRAME_STARTED, then the fence.
  If the fence is pending and the unsigned difference between starts and
  publications is two, a saved result and a running frame occupy both positions.
  With source 10 enabled, use `GraphicsWait` with the sampled publication count.
  The saved result will publish at the next blank, so finite waits keep their
  deadline. Recheck access and the fence after waking. In every other pending
  case that can wait, yield so a start between blanks is observed promptly.
- *Published* means the picture is on screen. Source 10 rises in that tick.
  PUBLISHED_COMMIT is the durable stamp. A later start alone cannot retire the earlier fence.
  For an infinite publication wait, sample FRAME_PUBLISHED before polling
  the fence and pass that count to GraphicsWait. This covers a publication
  that races the poll and starts the next frame before the task sleeps.
- With interrupts off a wait that would have to sleep returns BUSY, as every call does; a poll
  (timeout 0) still returns PENDING. A fence is valid from the session's bind frame to the last
  commit it issued; an event other than 1 or 2 is INVALID.
- A timeout counts vertical blanks: `timeout_ms` is rounded up to whole frames at 60 Hz, as in
  LIBGFX v3.

**`AevumG2Frame`** is fourteen words: the frame state, the last fence issued, started and
published, the cost and the remaining edges of the frame in flight, the deferred flag, and of
the last submit its passes, commands drawn, transfers, summed cost, text bytes uploaded and
bank words written, and `refusal`: 0, or for a submit the device refused, COMMIT_RESULT's code
in bits 7:0 and the refused command's list node in bits 31:16 ([release and debug
builds](#release-and-debug-builds)). `bank_words` counts the words the submit's owner
parts wrote: 16 for each descriptor slot written whole (one the shadow does not know), one for
each other descriptor word written, one for each list word (the closing `JUMP 512` included)
and one for each surface slot withdrawn. The gate words that the commit span writes
are not counted. The state, cost, remaining and deferred words are the device's FRAME state,
FRAME_COST, FRAME_REMAINING and DEFERRED as the call reads them.

Under [completion-driven RTL](../devices/mmio-v14.md#frame-timing-profiles), `cost`,
`remaining` and the COMMIT_COST returned through `g2_raw_result` read zero. Use fences for
start and publication waits. Software estimates such as `submit_cost` still describe
list construction and can differ from hardware time.

**The owner part.** One device frame's owner part takes the transfer slots 192 to 254 and then
32 to 191, at most 223 transfers and 13 surface slots (3 to 15), with list words from 1 and a
closing `JUMP 512`. A part is written only after the session's previous commit has started,
and slots that an earlier part named and this one does not are withdrawn (word 3 zero) before
the commit. While the scene is leased a part writes nothing and its commit returns BUSY.

**The submit's counts.** A submit clears the last submit's counts when it starts, and each of its
parts adds to them, so `passes`, `transfers`, `submit_cost` and `bank_words` cover every pass.
`commands` counts the commands that took at least one transfer. A submit that fails leaves the
counts of what it committed, none for a submit that committed nothing. Raw mode and a scene
lease make `g2_submit` return BUSY before it waits for the slot.

### How the library waits

The shared driver objects ask the host for one of two waits. `host.c` maps them so (*ruling
V15*):

| Hint | The library's wait |
| --- | --- |
| `AEVUM_GFX_WAIT_NONE` for validation, slot availability, STARTED with room to progress or busy upload window | `TaskYield` and poll again |
| `AEVUM_GFX_WAIT_FRAME` for publication or an upload lock | `WaitFrame`. Infinite publication waits use `GraphicsWait(p)` while in flight |
| `AEVUM_GFX_WAIT_BLIT` | Never asked |

A STARTED wait blocked by a full latch calls `GraphicsWait(p)` directly.
`p` is read before the frame state because a publication that fell between the two reads would
otherwise leave `GraphicsWait` asleep until a later publication, which might never come. Every
wait is followed by the epoch test.

### Guarded spans

The reused driver objects hold no test for a screen that changed hands, and a lender is not
held: it runs on while its screen is lent. So the library, not the shared code, makes every
device write safe (*ruling V16*). No shared file changes for it.

- **A guarded span** is: interrupts off (`gfx_irq_save`, which nests, since `host.c` defines
  it), `g2_access`, then the writes, then interrupts restored. `g2_access` is `GraphicsOwned()`
  and the epoch compare, both one word read without the lock. A borrow cannot land inside the
  span, so a span that passed the test writes to a device that is still the session's. A span
  that fails writes nothing and the call returns CONFLICT or LOST.
- **Bank writes.** Each descriptor slot, 16 words, and each run of at most 16 list words is one
  guarded span.
- **The commit.** The library calls `gfx2_commit_start` inside a guarded span of its own. It
  then finishes the PENDING span itself, before it returns and before any other wait: it yields
  until the copy window has ended and calls `gfx2_commit_settle` inside a guarded span. If the
  test fails there, it clears `gfx2_state.settling` and writes nothing: the kernel's release at
  the handover has already discarded that commit. `settling` is therefore
  false whenever `gfx2_wait` or an upload runs, so the shared code's own unguarded settle never
  writes GFX_CONTROL for the library.
- **Uploads.** Once per upload, the library checks whether a block store can
  read the entire source in place. For aligned RAM outside the data-stack homes, each
  guard pushes up to four chunks: each opens the
  [upload window](../devices/mmio-v14-upload.md) and pushes up to 1,024 bytes
  with one MOVEW, so one ownership test covers 4 KiB. A refused push aborts the
  window, and a busy one ends the span at that chunk. Other sources
  use `gfx2_pack_begin` and `gfx2_pack_add` before the guard, then
  `gfx2_pack_send(false)` inside it. Both paths sample a busy or locked
  window before restoring interrupts. Wait outside the guard with the FRAME
  hint for a lock and the NONE hint for a busy window. Every retry checks
  ownership and epoch again. Progress counts only complete chunks.
- **Everything else the library writes** is in a guarded span too: `gfx2_set_init` (five list
  words and two slots, one span), the bind frame's slots, each run of at most 16 palette, region,
  glyph or Display Copper words, the presentation and glyph control registers, and
  GRAPHICS_RELEASE.
- **Which test a span makes.** Normal spans test owned and the session's epoch. Three calls use
  a different test, because they run when the epoch is known to have changed:
  - `g2_open` records the epoch right after `GraphicsAcquire` and tests against that.
  - `g2_restore` reads the epoch once at its start, while it owns the screen, and its spans test
    owned and that value. It records the value only at its end, so a borrow during
    `g2_restore` makes the next call return CONFLICT, then LOST, and the program calls
    `g2_restore` again.
  - `g2_close` tests ownership alone. A session that is lent away writes nothing at close: it
    ends the session's state, and the claim ends with the task, as LIBGFX v1's does.
- **`gfx2_route_current`**, which `v2_upload.o` asks, is defined in `host.c` as
  `GraphicsOwned() && GraphicsEpoch() == g2_state.epoch`: owned and the same epoch. With the
  calls above it is asked only from `lock_wait`, which the library never reaches, and from
  nothing else it links. It is defined so the link closes and so that any path missed here
  still fails safe.

What this leaves: a lender that was preempted inside one guarded span cannot exist, because
the span has interrupts off. A lender preempted between spans fails the next one. A failed span
also invalidates the [shadow](#incremental-writes), because the words before it were written and
the ones after it were not.

**Optional inline command processor.** When GFX_STATUS bit 10 is set, the processor
can discover an invalid command after STARTED. Bit 9 reports failure of the commit
identified by FRAME_COMMIT. A publication wait for that commit returns
`AEVUM_DEVICE_INVALID`. Earlier writes may have completed, and an older saved
frame can still publish. The rejected frame never generates its own publication
interrupt. Software checks the result before retrying. The full preflight path
keeps both bits clear.

**What has been checked against the code.** `gfx2_commit_start` (`v2_commit.c`) tests only
`part_owned`, which is OK for an owner with no scene. `gfx2_commit_settle` writes
GFX_CONTROL = ONCE whenever the commit state is PENDING and `settling` is set. `gfx2_wait`
(`v2_fence.c`) and `lock_wait` (`v2_upload.c`) call that settle. The packed upload path
uses `gfx2_pack_send(false)` so that `send` never waits inside the guard.
The direct path handles the OPEN result and block store itself. `gfx2_set_init` and `gfx2_slot_write` write
the bank with no test. Each nests its own `gfx_irq_save`, which `host.c` defines, so the
library's outer span holds across them. None of these functions needs to change.

**Frame rate.** Explicit submissions dispatch as soon as eligible. A short blocking
submit can publish every refresh. Longer submissions can overlap the remaining time
to presentation when using STARTED. Raw list and descriptor writes also wait for a
writable slot, returning BUSY if sleeping is disabled. Incremental updates use the
submitted bytes inherited at dispatch.

## Palette and display

These reach block RAM and registers that peripherals v14 keeps. They are small calls of the
library's own, over the same addresses LIBGFX's shared code uses.

| Call | Reaches |
| --- | --- |
| `g2_palette_set(uint32_t which, uint32_t first, const uint32_t *rgb, uint32_t count)`, `g2_palette_get` | The raster palette (`which` 0) or the scene palette (1) |
| `g2_present(const AevumG2Present *p)` | The presentation registers: control, origin, clip and key, which place the scene pair on the raster |
| `g2_region_set(uint32_t index, const AevumG2Region *r)` | The raster region table |
| `g2_glyphs`, `g2_glyph_cells`, `g2_glyph_rows`, `g2_glyph_move`, `g2_glyph_load` | The glyph plane, with LIBGFX v1's arguments |
| `g2_glyph_read(uint32_t offset, uint8_t *bytes, uint32_t length)`, `g2_font_read(uint32_t first, uint8_t *rows, uint32_t glyphs)` | Read glyph RAM or the console font, respectively |
| `g2_copper_commit(const uint32_t *moves, uint32_t count)`, `g2_copper_disable(void)` | The Display Copper: the inactive bank, DISPLAY_COPPER and the wait for its latch |

- The value macros a program passes (`AEVUM_COPPER_MOVE`, the target codes, `AEVUM_PACK_XY`)
  come from `aevum_gfx_values.h` (Stage 8 ruling K19), which both libraries' headers include.
- The Display Copper is not latched while a frame runs
  ([peripherals v14 ruling R5](../devices/mmio-v14.md#rulings)), so
  `g2_copper_commit` may wait more than one blank, and with interrupts off returns BUSY.
- There is no scene Copper call. Row effects on a scene are `ROWTAB` in raw list mode.
- **Arguments and checks.** Every call tests the session first, as [the epoch](#holds-and-the-epoch)
  says (INVALID without the caller's session, CONFLICT or LOST), and then checks its arguments
  before it writes anything: a call that returns INVALID has written nothing. Each run of at most 16 words, or 64 bytes of glyph RAM or Font RAM, is one
  [guarded span](#guarded-spans), reads included, so a call that loses the screen part way
  returns CONFLICT or LOST with the runs before it written.
  - `g2_palette_set` and `g2_palette_get` take `which` 0 or 1, `first` 0 to 255 and `count`
    up to 256 − `first` entries of a word-aligned buffer. Each colour is 0 to `FFFFFF`.
  - `g2_present` takes the five words as the registers hold them: `control` 0 to 3, `origin`
    and `clip_origin` packed signed X and Y, `clip_size` packed width and height, `key` 0 to
    255. They are written in one span, `control` last.
  - `g2_region_set` takes `index` 0 to 15 and fields of 0 to 65,535, as LIBGFX's
    `gfx_region_set`.
  - The glyph plane is the 1024 raster's. In the 640 mode `g2_glyphs`, `g2_glyph_cells`,
    `g2_glyph_rows`, `g2_glyph_move` and `g2_glyph_load` return INVALID, as LIBGFX v1's do;
    their arguments and checks are LIBGFX v1's and v2's. `g2_glyph_load` counts `first` in
    glyphs of the cell size the session last set with `g2_glyphs` (8 × 16 after the open).
    `AEVUM_G2_GLYPH_8X16` 0, `AEVUM_G2_GLYPH_8X8` 1 and `AEVUM_G2_GLYPH_16X16` 2 name the
    cells.
  - `g2_glyph_read` reads `length` bytes from `offset`, with `offset + length` at most 32,768.
    `g2_font_read` reads the 16 rows of each of `glyphs` glyphs from `first`, with `first +
    glyphs` at most 256. Both work in either resolution on extended V2.
    On [V2](../devices/mister-compact-v2.md#display), `g2_font_read` uses
    the guest copy of the 8 × 16 boot font in either resolution. Each row is
    one byte with the left pixel in bit 7. The same rows supply raster text.
    `g2_glyph_read` and the glyph plane calls return UNAVAILABLE on V2.
  - `g2_copper_commit` takes `count` moves, at most 1,023, of two words each:
    `AEVUM_COPPER_MOVE(line, target)` and the value. It checks them as LIBGFX v1's
    `gfx_copper_move` checks a display move (line below 768, lines in order, at most 8 on a
    line, a display target and its value rule), writes them and an END to the bank that is not
    live, selects that bank and returns OK once the selection is live. A bank that is still live
    because the last selection has not latched is waited for first. `g2_copper_disable` selects
    no list and waits the same way. Each wait is at most 64 vertical blanks, then CONFLICT.
    With interrupts off both return BUSY before they write anything.
- **What the library keeps.** The presentation words and the glyph words (control, font and
  origin) the session last wrote, which `g2_restore` writes again (design ruling V11). The
  open keeps presentation off and the glyph plane off.
- All of this is *content* in the sense of [the epoch](#holds-and-the-epoch): after `LOST` the
  program sends it again.

## Assets

An asset is a word-aligned extent of the asset heap, VRAM `800000` to `VRAM_SIZE − 1`. It is
the only kind of uploaded resource the library has. This is the asset half of Stage 7 Task 12,
with its rulings (L17) and these changes.

| Call | Result |
| --- | --- |
| `g2_asset_alloc(uint32_t bytes, uint32_t flags, uint32_t *asset)` | First fit, 64 handles with a generation; OK, INVALID, NO_SPACE. `AEVUM_G2_ASSET_PAGE` (1) starts and ends the extent on 64 KiB upload pages |
| `g2_asset_fits(uint32_t bytes, const uint32_t *freed, uint32_t count)` | Whether `g2_asset_alloc` with flags 0 would find `bytes` once the `count` assets in `freed` were freed; OK, INVALID, NO_SPACE. Changes nothing |
| `g2_asset_free(uint32_t asset)` | BUSY while a committed, unpublished frame or a free-running raw list names it |
| `g2_asset_info(uint32_t asset, AevumG2Asset *out)` | Its VRAM address, bytes, surface description and whether it is lost |
| `g2_asset_upload(uint32_t asset, uint32_t offset, const uint8_t *bytes, uint32_t length, uint32_t *done)` | Uploads under [LIBGFX v3's upload rules](libgfx-v3.md#uploads-refusal-and-retry); `offset` and `length` are multiples of 4 |
| `g2_asset_surface(uint32_t asset, uint32_t width, uint32_t height, uint32_t stride, uint32_t format)` | Describes the asset as a surface, 1 bpp or 8 bpp, so draw commands can name it |

- **Locks.** The device refuses an upload to a 64 KiB page that a pending or running list
  names. `g2_asset_upload` waits for that lock, which ends at the latest when the frame in
  flight is published, and returns BUSY where it cannot wait. Reusing the same page
  can serialise uploads and rendering. The delay depends on when the lock clears
  and how much work remains before the next refresh. Alternating assets on separate
  pages lets the program upload one while drawing from the other. `AEVUM_G2_ASSET_PAGE` keeps one
  asset's lock from delaying an upload to its neighbour.
- **Lost.** After an epoch change every asset is marked lost. The handle, the extent and the
  surface description stay. The mark clears at the first successful `g2_asset_upload` to the
  asset, and the program is responsible for uploading all of it. Drawing from a lost asset is
  not refused: it draws whatever VRAM holds. `g2_asset_info` also reports an asset lost while
  the kernel's epoch differs from the one the session recorded, before `g2_restore` marks it.
- **Arguments and checks.** `g2_asset_upload` and `g2_asset_free` test the session and the
  epoch first; `g2_asset_alloc`, `g2_asset_fits`, `g2_asset_info` and `g2_asset_surface` test only that the
  caller has the session. Then the arguments, and a call that returns INVALID has changed
  nothing.
  - `g2_asset_alloc` takes 1 or more bytes, rounded up to a word, and flags 0 or
    `AEVUM_G2_ASSET_PAGE`; a page asset takes whole 64 KiB pages from a page boundary. A size
    the heap cannot hold, or a 65th live asset, is NO_SPACE. A handle is a generation above the
    slot in its six low bits, so a freed handle is INVALID from then on.
  - `g2_asset_free` is BUSY while a committed frame that is not yet published names a surface
    at the asset's VRAM address. It does not wait.
  - `g2_asset_upload` takes an `offset` and `length` that are multiples of 4 with
    `offset + length` inside the asset's bytes, and a source inside RAM; `done` may be NULL. It
    sends chunks of at most 1,024 bytes, each in one [guarded span](#guarded-spans). A source
    suitable for a direct block store goes straight to the window. Other input is packed before the span
    and goes by `gfx2_pack_send(false)`. A locked page is waited one vertical blank at a time,
    at most 64, then I/O; a page that a list running freely (neither STOP nor ONCE) locks is
    REFUSED at once; a busy window is yielded, at most 1,024 times, then BUSY. With interrupts
    off a refused chunk ends the call with BUSY. A span that fails ends it with CONFLICT or
    LOST. `*done` is the bytes written before the call ended, and the lost mark clears only
    when the whole range was written.
  - `g2_asset_surface` takes format `AEVUM_G2_1BPP` (1) or `AEVUM_G2_8BPP` (8), any other
    value INVALID; width and height 1 to 4,096; a stride at least the row bytes,
    `ceil(width × bpp / 8)`; and an extent, `(height − 1) × stride` + row bytes, inside the
    asset's bytes. Until it is called the description is zero.

## The draw list

The retained command list of the design's owner decision 3. It is the program's memory, linked by the
program, and the library holds no copy of it.

```c
typedef struct AevumG2Cmd {
    struct AevumG2Cmd *next; /* the program's link; NULL ends the list */
    uint8_t op;               /* AEVUM_G2_OP_* */
    uint8_t mode;             /* logic mode 0 to 3, as BLIT_MODE of v11; bit 7 hides the command */
    uint16_t reserved;        /* zero */
    int16_t x, y;             /* destination origin on the raster */
    int16_t w, h;             /* size; the end point for a line */
    uint32_t color;           /* see the table */
    uint32_t source;          /* an asset handle, AEVUM_G2_FRONT, or the glyph pointer of text */
    int16_t sx, sy;           /* source origin; for text the glyph count and the capacity */
    uint32_t lib[3];          /* the library's; zero when the command is made */
} AevumG2Cmd;

typedef struct { AevumG2Cmd *first; uint32_t lib[4]; } AevumG2List;
```

| Op | Draws | Fields |
| --- | --- | --- |
| `CLIP` | Nothing. It sets the clip for the commands after it, until the next `CLIP`. A list starts with the whole raster | `x, y, w, h` |
| `FILL` | A rectangle | `color` |
| `COPY`, `KEY` | A rectangle from a surface asset, or from `AEVUM_G2_FRONT`, the picture on screen | `source`, `sx, sy`; the key in `color` |
| `EXPAND` | A 1 bpp asset as foreground and optional background | `color` = fg, bg in bits 15:8, bit 16 opaque |
| `LINE` | The [v11 line](../devices/mmio-v11.md#line) from `(x, y)` to `(w, h)`; coordinates −16,384 to 16,383 | `color` |
| `TEXT` | `sx` glyphs of the 8 × 16 font from the bytes at `source`, at `(x, y)` | `color` as `EXPAND`; `sy` the capacity |

- **Whole or not at all.** A command becomes one transfer, or two for opaque text in a logic
  mode other than replace (a `FILL` and a transparent `EXPAND`). Its transfers are always in
  one device frame. A command the clip removes takes no transfer.
- **Clipping** is the frame builder's ruling F10: rectangles are clipped by the library and
  issued on the raster surface, and lines, expands and text under a clip smaller than the page
  draw to a window surface of the clip, so the device clips them with V1's pixels.
- **Results are V1's.** Every transfer is the V1 Blitter operation of the command-list ISA, so a
  draw list and the same LIBGFX calls give the same bytes.
- **Edits.** The program may change any field and any glyph byte, relink, insert and remove
  between submits, and tells the library nothing: every submit reads the whole list
  ([incremental writes](#incremental-writes)). It must not edit a list while a `g2_submit` of
  it is running.
- **The walk is bounded.** The walk counts every node, hidden commands and `CLIP` included. A
  list of more than 16,384 nodes (8 passes of 2,048) returns INVALID and commits nothing. A
  cycle always looks like that, so a cyclic list returns INVALID instead of hanging. Measure
  and submit make the same walk.
- **What a command may hold.** The debug build ([release and debug
  builds](#release-and-debug-builds)) checks every command that is not hidden before it writes
  anything, and the list is INVALID, with nothing committed, when one breaks a rule:
  an op outside 1 to 7; `mode` bits other than the logic mode and `AEVUM_G2_HIDE`; `reserved`
  not zero; a negative `w` or `h` outside `LINE`; a `FILL`, `KEY` or `LINE` colour above 255; an
  `EXPAND` colour with bits above 16; a `COPY` or `KEY` source that is neither
  `AEVUM_G2_FRONT` nor a live asset with an 8 bpp surface; an `EXPAND` source that is not a
  live asset with a 1 bpp surface; a line coordinate outside −16,384 to 16,383; a node that is
  not a whole word-aligned command in RAM; a `list` or `fence` pointer that is not a word in RAM;
  submit flags outside the four. A hidden command is not checked. A size of 0 draws nothing.
  A list that a program changes while its `g2_submit` runs (which it must not) is drawn as the
  submit's walk found it, or is INVALID when the change is seen. A submit walks the list once,
  emitting every command, before it waits or writes anything; a list of more than one pass is
  walked again pass by pass, each walk bounded by what the first counted for that pass, and a
  pass that is not exactly what was counted (its nodes, commands and transfers, and the node
  after it) is INVALID and is not committed. Passes already committed stay committed, without
  the flip, so the picture on screen does not change (a ruling of plan Task 7B, accepted by the
  owner 2026-12-12).
- **Clipping, exactly.** `CLIP` keeps what of its rectangle lies on the page. A `FILL` is its
  rectangle cut by the clip. A `COPY` or `KEY` is cut as LIBGFX's `gfx_blit` cuts one: by the
  clip and by the source surface placed at `(x − sx, y − sy)`, the source point following the
  rectangle's corner. An `EXPAND` or a `LINE` is issued whole on the window surface of the clip
  (slot 1 when the clip is the page), and takes no transfer when its rectangle, cut by the clip
  and the source, or its bounding box, cut by the clip, is empty. An expand whose origin lies left
  of or above the clip is moved with its source point to the clip's edge first, which draws the
  same pixels.
- **The front page.** A `COPY` or `KEY` from `AEVUM_G2_FRONT` reads descriptor slot 2, the raster
  front page: the picture published last when the frame starts. A command has no destination
  field, so the front page can never be one.
- **Surfaces.** An asset source is a surface of the asset's start address, its size and stride
  as `g2_asset_surface` gave them; windows and assets that are the same surface share one slot.
- **`g2_list_init(AevumG2List *list)`** zeroes the library words. `g2_list_measure(const
  AevumG2List *list, AevumG2Measure *out)` reports the passes, commands drawn, transfers and
  cost a submit would take, without touching the device: the cost is the sum of each pass's
  upper bound, the 4,168 edges of an empty frame included. It makes the submit's walk and gives
  its results, INVALID and NO_SPACE included; it needs the caller's open session, for the raster
  mode, and is INVALID without one.

### Text commands

A text command's glyphs are packed into a 1-bit image and drawn by one `EXPAND`, as LIBGFX v3
ruling G16 has it: a string is one command operation.

- **Growing.** The glyph count `sx` may change from 0 to the capacity `sy` at any submit. The
  capacity is 1 to 128, fixed when the command first appears in a submitted list, and reserves
  the command's place in the atlas. Typed text is one command whose count grows.
- **The atlas** (*ruling V3*). `g2_text_atlas(uint32_t lines)` takes two equal page-aligned
  extents from the asset heap, each a 1 bpp surface 1,024 pixels wide, 128 bytes a row, with 16
  rows for each line: 32 lines to a 64 KiB page. A text command takes a place of
  `4 × ceil(capacity / 4)` bytes by 16 rows. One surface slot names the whole atlas, so the
  number of text commands is not bound by the 13 surface slots.
- **Two copies, used in turn.** A submit names one copy, in every pass, and uploads to it
  before its first pass. The device locks that copy's pages until the submit's last frame is
  published. So the next submit names the other, and a changed text command is uploaded to each
  copy when that copy next comes up: two uploads for each change, on consecutive submits, and
  no wait. This keeps typing at 60 Hz.
- **What changed.** `g2_text_atlas` also takes `128 × lines` bytes of the program's heap, a
  copy of the glyph bytes each place last held. A submit compares a text command's glyphs and
  count with that copy. Where they differ it updates the copy and marks the place stale in both
  atlas copies; the command's library words hold the two marks.
- **The font** is Font RAM's, read into a 4,096-byte RAM cache, a glyph's rows at its first
  use. `g2_font_reload(void)` empties the cache and marks every text command changed.
- **No atlas, or no room in it:** the submit returns NO_SPACE and commits nothing.
- **What a text command may hold** (the debug build checks it): a capacity `sy` of 1 to 128, a
  count `sx` of 0 to the capacity, a colour as `EXPAND`'s. Both builds check that the count's
  bytes at `source` are in RAM (INVALID otherwise), since the library reads them. The release
  build takes a capacity outside 1 to 128 as the nearest of the two and a count outside 0 to the
  capacity as the nearest, so a command never reaches past its place.

**How the library keeps the atlas** (plan Task 8):

- `g2_text_atlas(lines)` takes 1 to 256 lines (INVALID otherwise; a copy is at most 4,096 rows)
  as two assets of `2,048 × lines` bytes, page-aligned, whose surfaces name each copy's start.
  The program's heap holds 128 bytes a line of glyphs, a byte a line of room and the places. A
  second call gives the old atlas back, BUSY while a frame in flight names it, and every command
  takes a new place at its next submit. A call that returns NO_SPACE has already given the old
  atlas back and leaves none. The open empties the atlas with the asset heap.
- **Places** are taken first fit over the lines in the walk of the submit that first draws the
  command, and are given back only by the next `g2_text_atlas` (and by the close, with the
  atlas). A place belongs to the command object, by its library words, which hold the atlas's
  generation, the place and the font generation it was compared at: a command keeps its place,
  and its capacity, from its first submit wherever it is linked. A program that makes a fresh
  command object each frame takes a new place each frame and gets NO_SPACE once the atlas is
  full; a copy of a command struct shares the original's place, so the two overwrite each
  other's glyphs. A command whose capacity is raised after its first submit is INVALID in the
  debug build and keeps its first capacity in the release build. A measure takes no place.
- **The stale marks** of a place, one for each copy, are kept with the place in the atlas, so the
  upload finds them without walking the list. The upload draws a place from the glyphs it holds
  and the font cache, one row of the place a chunk, since the rows are 128 bytes apart in the
  copy. It runs after the slot wait of the first pass and before the owner part is written;
  `text_bytes` counts its bytes. A submit that names no text uploads nothing.
- **Which copy.** A submit names the copy the last committed frame did not name (copy 0 after a
  frame that named none). That copy is in no set the device holds, so its uploads are never
  locked: with interrupts off they complete, or the call is BUSY only because another upload is
  open.

### Passes

One device frame of the library holds 510 list words, 223 transfers, 13 surfaces, 2,048
decoded commands and 8,000,000 edges: the owner part's share under the frame builder. A draw list that needs more is drawn in *passes* (*ruling V4*).

- Passes 1 to k − 1 are frames without a flip, which draw the back page and leave the display
  as it is (the frame builder's ruling F8). Pass k carries the flip. The picture therefore
  appears at once, complete.
- A pass ends where the next command's transfers, surfaces or cost would not fit. Commands are
  never split and never reordered.
- Each pass must start before the next is written. Two starts can share a refresh
  interval. Publishing k passes takes at least k blanks, including the no-flip passes.
  With interrupts off, or with `AEVUM_G2_NOWAIT`, a list of more than one pass returns BUSY.
- More than 8 passes returns NO_SPACE with nothing committed.
- A submit measures first, so a list is known to fit before its first pass is committed. The
  measure is the walk that builds the first pass: each command is emitted once a submit, and
  again for each pass after the first.

### Incremental writes

One rule, with nothing for the program to remember (*ruling V13*): **every submit turns every
command into its transfers again, and writes to the bank only the words that differ from what
the library last wrote there.**

- **The shadow.** The library keeps in RAM what the owner part holds: list words 1 to 224 (223
  transfers and the closing `JUMP 512`), words 0 to 9 of each of the 223 transfer descriptors
  (words 4 and 5 always zero, 10 to 15 zero and written only with the whole slot) and the four
  of each of the 13 surfaces, about 10 KiB. The pass being built takes about as much again in
  RAM, so the two are about 20 KiB of static storage. A COMMIT leaves the working copy as it was, so
  the shadow stays true from one submit to the next.
- **A submit** walks the list, clips and emits each command into a pass in RAM, and compares
  word by word. An unchanged list writes no bank word. A moved sprite writes the words of its
  descriptor that changed. A command that gains or loses a transfer (a fill moved outside the
  clip, text switched to a logic mode), or that needs a new surface, shifts the list words and
  slots after it, and those differ and are written. Nothing is special-cased.
- **The shadow is invalid**, so that every word is written, after every `gfx2_set_init`
  (`g2_open`, `g2_raw_end`, `g2_restore`), at `g2_raw_begin`, whose spans zero the list
  words, whenever a submit or a part sees a scene lessee (who owns slots 32 to 191), after a
  submit of more than one pass, whose
  later passes overwrote the part, after any failed guarded span, and after a submit that
  returns anything but OK once it has written a bank word. The library keeps a generation for
  this and checks it first: a part is compared with the shadow as it is built, so nothing
  invalidates the shadow between a part's build and its commit, and `AEVUM_G2_REBUILD`
  invalidates it before the walk. The kernel's zeroing at a handover is seen as LOST, and the
  `g2_restore` that LOST requires runs `gfx2_set_init`.
- **A shadow word changes only when its span has written it.** So the shadow never claims a
  word the bank does not hold.
- **The result does not depend on history.** Whatever the program edited, touched or not, a
  submit of a single-pass list leaves the owner part equal to a full write of that list. An
  incremental write and a `AEVUM_G2_REBUILD` submit commit the same bank words.
- `AEVUM_G2_REBUILD` (8) in the submit flags invalidates the shadow for that submit.
- **The cost** is CPU: one emit for each command each frame, whether or not it changed. Task 17
  measures it. If it is too high for long static lists, a later version may let a program mark
  a run of commands unchanged; this version has no such mark, so no edit can be missed.

### How a program draws a frame

```c
static AevumG2Cmd background = { .op = AEVUM_G2_OP_FILL, .w = 1024, .h = 768, .color = 1 };
static AevumG2Cmd title = { .op = AEVUM_G2_OP_TEXT, .x = 16, .y = 16, .color = 15, .sy = 64 };
static AevumG2Cmd ship = { .op = AEVUM_G2_OP_KEY, .w = 32, .h = 32 };
static AevumG2List list;

void frame(void)
{
    uint32_t fence;
    AevumDeviceStatus status;

    ship.x = ship_x;                 /* move a command */
    title.sx = typed_count;          /* the text grew */
    status = g2_submit(&list, AEVUM_G2_FLIP, &fence);
    if (status == AEVUM_DEVICE_LOST) {
        g2_restore();                /* the session is back on the device */
        load_assets();               /* palettes, glyph cells and every asset again */
    }
}
```

The list is linked once (`background.next = &title`, and so on), the atlas is taken once, and
each frame edits what moved and submits. A program that has nothing new to show need not
submit: the last picture stays.

## Release and debug builds

Command validation is a debug feature (owner decision 2026-12-12): the library trusts the
program's commands, as real systems do, and the device refuses a list it cannot run. The two
builds are the same objects with one file each (`system/libg2/flavour/release.c` or
`debug.c`); the compiler has no `-D`, so a program chooses by the object it links.

| Build | Object | Installed as | Checks |
| --- | --- | --- | --- |
| Release | `build/libg2.o` | `/SYS/LIB/LIBG2.O` | None of a command's fields |
| Debug | `build/libg2-debug.o` | `/SYS/LIB/LIBG2D.O` | Every rule of [what a command may hold](#the-draw-list) and [of a text command](#text-commands), and the node walk before the first emit |

**Both builds keep** every ownership and epoch test, every guarded span, the node bound (16,384
nodes, INVALID past it, so a cyclic list always ends), each node a whole word-aligned command in
RAM, the pass bounds (223 transfers, 13 surfaces, 8,000,000 edges, 224 list words, 8 passes),
the re-walk of each later pass checked against what the first walk counted, and the `list`,
`fence` and flag checks of the call. Whatever a command holds, the library writes only the
owner part's slots (192 to 254, 32 to 191, 3 to 15) and list words 1 to 224, as it builds them.

**The release build** turns a command as it stands into transfers. A field the device does not
accept is written as it is (a colour above 255 in COLOR), an unknown op becomes a transfer with
an opcode the device refuses, and a source that is not a live asset with a surface of the right
format becomes surface slot 0, which the device refuses. Mode bits above the logic mode, the
reserved word, a negative size (which draws nothing) and the high bits of an `EXPAND` colour are
ignored. After the bound of 8 passes it counts the remaining nodes without emitting them.

**A refused submit.** When the device refuses a pass, `g2_submit` returns
`AEVUM_DEVICE_REFUSED` and the pass is not committed; passes before it stay committed without
the flip, so the picture on screen does not change. `g2_frame_status` reports `refusal`:
COMMIT_RESULT's code in bits 7:0 (the [command-list ISA](../graphics/command-list-v1.md#validation)
codes) and in bits 31:16 the list node, counted from 0 over every node of the list (hidden
commands and `CLIP` included), of the command whose transfer the device refused, or `0xFFFF`
when the refused word is not a command's (a descriptor checked first, index 0). The shadow is
invalidated, so the next submit writes every word, and the refused commit's stamp is never a
fence: the next submit does not wait on it. A submit that is not refused reports `refusal` 0.

**Cost** (edges a submit, 7C): release 64,139 and debug 70,238 for an unchanged 20-fill list;
see the perf log.

## Raw list mode

The list half of Stage 7 Task 12, renamed. It was LIBGFX v3's "advanced access", which is
withdrawn from LIBGFX (owner, 2026-12-12) and specified here alone. A program in raw mode writes
raw words of the [command-list ISA](../graphics/command-list-v1.md) and the
[pixel-processor ISA](../graphics/pixel-processor-v1.md). The library does not check them; the
device does, at COMMIT.

| Call | Result |
| --- | --- |
| `g2_raw_begin(void)` | Waits for the last frame's publication and enters raw mode; BUSY while a scene lease is held |
| `g2_raw_words(uint32_t first, const uint32_t *words, uint32_t count)` | Writes list words of the working bank |
| `g2_raw_slot(uint32_t slot, const uint32_t *words)` | Writes the 16 words of descriptor slot 1 to 254 |
| `g2_raw_managed(slot, asset, offset, width, height, stride, flags)` | Binds a VRAM-backed PP view. All arguments are uint32_t. |
| `g2_raw_patch(const AevumG2Patch *patches, uint32_t count)` | Writes individual words in free slots 32 to 254 |
| `g2_raw_commit(uint32_t flags, uint32_t *fence)` | Commits, in a guarded span, and finishes the PENDING span before it returns. `AEVUM_G2_RAW_REPEAT` (1) free-runs; `AEVUM_G2_RAW_FLIP_RASTER` (2), `AEVUM_G2_RAW_FLIP_SCENE` (4) |
| `g2_raw_result(uint32_t *code, uint32_t *index, uint32_t *cost)` | COMMIT_RESULT and COMMIT_COST of the last commit |
| `g2_raw_stop(void)` | Sets STOP and waits for the frame state IDLE |
| `g2_raw_end(void)` | Stops, leaves raw mode and initialises the working set again |

- The program has all 1,024 list words and slots 1 to 254. The library keeps slot 0, so the
  display pairs stay the session's, and slot 255.
- `g2_submit` returns BUSY in raw mode. Assets, the palette, the display calls, `g2_frame_wait`
  and `g2_frame_status` keep working.
- A refused commit returns INVALID, the previous list stays in force and `g2_raw_result` tells
  why. An upload to memory that a free-running list names returns REFUSED at once.
- For a managed view use slots 1–31 and a live asset. Choose `AEVUM_G2_INPUT4`,
  `AEVUM_G2_INPUT8` or `AEVUM_G2_MAP8`, optionally OR with `AEVUM_G2_WRAP`.
  Offset and stride are bytes. Width and height are pixels, each 1–4,096.
  Invalid arguments, short rows and views extending past the asset return INVALID.
  A lost backing returns LOST. The asset may exceed physical TRAM capacity.
  Sampling needs no LOAD. A LOAD to such a slot is an optional prefetch.
  `g2_raw_slot` also accepts the MANAGED bit (`AEVUM_G2_MANAGED`) in word 3.
  Both paths protect the backing extent for uploads and frees like a VRAM
  surface. Keep the asset live for every intended replay. Unmarked scratch
  continues to support explicit copies.
- `LOST` ends raw mode: `g2_restore` leaves it, and the program enters it again.

**The calls in detail.**

- `g2_raw_begin` zeroes the list bank, so an unwritten list is `END`. It withdraws surface
  slots 3 to 31 (word 3 zero), since the device's upload locks take every valid surface there
  and an owner part or an earlier session may have left one; the other slots keep what they
  held. It returns BUSY in raw mode, while the scene is leased, and with interrupts off
  while the last frame is unpublished.
- `g2_raw_words` returns INVALID for a range past word 1,023, and `g2_raw_slot` for slots 0 and
  255. Each slot, and each run of at most 16 list words, is one guarded span.
- `g2_raw_patch` checks the complete batch before writing. In raw mode a zero count succeeds
  without reading the pointer. Otherwise pass a stable, word-aligned RAM array of at most 256
  triples. An out-of-range count, slot or word (outside 0 to 15) returns INVALID. Restricting the
  call to free slots keeps surface tracking intact. Writes follow array order in guarded groups
  of up to 16. A lost claim or epoch may leave earlier groups applied. No commit is implied.
  [LIBSCENE](libscene-v1.md) uses this call to update scroll and position words.
- `g2_raw_commit` first waits until the session's last commit has started, as `g2_submit` does,
  so no committed list is replaced before it ran. Its first span sets the frame descriptor's
  flip bits from the flags, writes STOP and ONCE and COMMIT; another commit's open copy window is
  BUSY there. On the observed PENDING it writes GFX_CONTROL 0 for `RAW_REPEAT` and ONCE
  otherwise. A refused commit writes GFX_CONTROL 0 again when a free-running list was in force,
  so that list resumes (STOP was set during the copy window, so it may skip one restart), and leaves `*fence` unwritten: only an accepted commit is a fence.
  The fence pointer is required. With interrupts off the call polls its own copy window, which
  is `BANK_COPY_EDGES` long, and is BUSY where it would wait for the last commit's start.
- `g2_raw_result` reads COMMIT_RESULT (the code and the word index) and COMMIT_COST, which a
  refusal leaves at the cost of the list in force. Each pointer may be NULL.
- `g2_raw_stop` waits for the last commit's start, writes STOP with ONCE and waits for the frame
  state IDLE, at most 64 vertical blanks. With interrupts off it is BUSY, writing nothing, while
  a frame runs.
- `g2_raw_end` stops, writes the bind frame's working set with surface slots 3 to 31 withdrawn
  (slots 1 to 31 hold upload locks), leaves raw mode, commits the bind frame and waits for its
  publication. It is BUSY with interrupts off.
- Outside raw mode the raw calls other than `g2_raw_begin` return INVALID.
- **What a raw list names**, for `g2_asset_free`: a VRAM or managed surface with VALID set and no display
  role in slots 1 to 31 whose extent overlaps the asset. Track up to three unpublished
  submissions (saved presentation, running list and queued list). A free-running list
  also counts while it can repeat, until stopped or its successor starts. The library
  retains surface references for these fences. The device uses the same slots for
  upload locks ([upload ruling U2](../devices/mmio-v14-upload.md#rulings)).
  The accepted lists can share a surface snapshot until slots 1 to 31 are
  written again. A descriptor patch leaves that snapshot intact. Only an accepted
  commit advances the history, even when the working surfaces have changed.

## True colour

A session opened with `AEVUM_G2_TRUECOLOUR` shows the true-colour raster of
[ADR 0071](../../archive/adr/0071-true-colour-desktop.md): RASTER is the mode's value plus 2, and
the raster pages are the 3 MiB pages at VRAM `000000` and `300000`, whose pixels are
little-endian `0x00RRGGBB` words with a pitch of 4,096 bytes in the 1024 mode and 2,560 in the
640 mode. The fixed VRAM map's staging and bitmap areas lie inside the second page, so the
session draws only through these calls, in raw list mode, and `g2_submit` returns
FAULT_UNAVAILABLE. Assets, uploads and the raw calls work as usual. The palette, the Copper and
the presentation registers do not affect the picture.

| Call | Result |
| --- | --- |
| `g2_tc_fill(x, y, w, h, rgb)` | Adds a fill of the rectangle with `rgb & 0xFFFFFF` |
| `g2_tc_blit(x, y, w, h, asset, offset, stride, flags)` | Adds a copy of XRGB words from the asset, `stride` bytes a row from `offset` |
| `g2_tc_commit(flags, fence)` | Writes the batch's list and commits it as `g2_raw_commit` does |

- The first call enters raw mode with `g2_raw_begin`. `g2_raw_end` leaves it.
- Rectangles are clipped to the screen; an empty one adds nothing and returns OK. A blit reads
  the clipped part of the source. With `AEVUM_G2_TC_REPEAT_ROW` every row reads the first
  source row, which makes a horizontal gradient from one row of words. Other flags are INVALID.
- A batch holds at most `AEVUM_G2_TC_OPS` (14) operations; one more returns NO_SPACE. The
  operations draw in order into the back raster page. Commit with `AEVUM_G2_RAW_FLIP_RASTER`
  to show the page at the next blank. Without it the next batch draws on the same page.
- Each operation is one word band over its rectangle: slots 3 to 16 hold the targets, slots 17 to
  30 the blit views and slots 160 and 161 the two programs, written again for every batch. A
  program using these calls keeps its own raw slots out of those ranges.
- A full-screen operation takes about 200 decoded commands of the frame's 4,096; the device
  refuses a commit past that cap as for any list.

## Holds and the epoch

The kernel counts changes of the graphics owner in `GraphicsEpoch` and saves nothing
([the kernel](../../archive/designs/2026-12-11-v2-library-design.md#the-kernel-stage-8-for-v2)). The library tests the epoch and ownership at the
start of every call that reaches the device, and again in every
[guarded span](#guarded-spans).

**Which calls test.** Every call that reads or writes the device or waits for it: `g2_submit`,
`g2_frame_wait`, `g2_frame_status`, `g2_asset_upload`, `g2_asset_free`, the palette and display
calls, `g2_text_atlas`, `g2_font_reload` and the raw calls. These do not, and work in every
state of an open session: `g2_caps`, `g2_close`, `g2_restore`, `g2_list_init`,
`g2_list_measure`, `g2_asset_alloc`, `g2_asset_info` and `g2_asset_surface`. So a program that
got LOST can ask `g2_asset_info` which assets to upload again.

| State | What calls return |
| --- | --- |
| The session owns the screen and the epoch is the one it recorded | Their results |
| Another task has the screen (lent away, or held and not yet resumed) | `AEVUM_DEVICE_CONFLICT`. Nothing is written |
| The session owns the screen again and the epoch changed | `AEVUM_DEVICE_LOST` from every call that tests, until `g2_restore` |

**What is lost.** Everything outside the program's own RAM:

- every asset's bytes, and the text atlas with them;
- the working set, which the kernel zeroes at each handover, and any commit that had not started;
- TRAM, both raster pages and the scene pages;
- the palettes, the glyph map and glyph RAM, the Display Copper banks and the region table,
  which the other program may have written.

**`g2_restore`** writes GRAPHICS_RELEASE, waits for IDLE, sets RASTER and the presentation and
glyph control registers to the values the session last set (the library keeps those few words
in RAM), initialises the working set, publishes the bind frame, marks every asset lost and
every text command changed, leaves raw mode and records the new epoch. It returns CONFLICT
while another task still has the screen. After it, the program sends its content again:
palettes, glyph cells, Copper list, regions and assets. Its next `g2_submit` then draws the
picture, because the draw list is the picture.

**A lender waits for its events.** CONFLICT returns at once, so a loop that submits again on
CONFLICT spins. A program that lends its screen waits for the type-9 events of
[kernel v6](kernel-v6.md#lending-the-screen), held and returned, before it
calls `g2_restore`.

**Waits end.** A task asleep in `g2_submit` or `g2_frame_wait` is woken by the epoch change and
returns CONFLICT or LOST. A fence issued before the change is never satisfied: waiting on it
returns LOST.

**A held program** does not run, so it sees none of this until `GraphicsResume`. Then it owns
the screen, the kernel has published a bind frame for its raster mode, which shows black, and
its first call returns LOST. The glyph plane is off and the region table is reset, so
`g2_restore` writes the glyph control word the session kept, and the program sends its regions
again.

**A device LOST** (prototype, [ADR 0070](../../archive/adr/0070-graphics-checks-in-software.md)
decision 3; [kernel v15](kernel-v15.md#device-lost)) is a second cause of the epoch change.
After a severe fault the device resets its engines and sets GFX_STATUS bit 11. The kernel
acknowledges it, empties its page tracker and raises the epoch, and the session keeps the
screen: its next call that tests returns `AEVUM_DEVICE_LOST`, as above, and a fence from
before is LOST. What is lost is the same list. The display registers the session set are
kept, and scanout shows the last published raster. `g2_restore` brings the session back, and
the program sends its content again, as after a handover. A device LOST queues no type-9
event: a program learns of it from `AEVUM_DEVICE_LOST`.

**The page locks** (prototype, ADR 0070 decisions 4 and 5). Every COMMIT and every upload OPEN
the library makes goes through the kernel's page tracker
([kernel v15](kernel-v15.md#the-page-tracker)). An OPEN whose pages a live set holds, the
library's own or another task's, is not written; the library waits for it as for a refusal
with result 4, which a device that still tests pages itself may also return.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
