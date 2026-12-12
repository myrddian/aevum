<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 graphics design · LIBGFXCORE and the G2 driver

13 December 2026 · [ADR 0040](../../adr/0040-graphics-core-and-g2.md) accepts the
architecture. The [managed ABI](../../../spec/abi/libgfxcore-v1.md) and
[trusted driver](../../../spec/abi/libg2-driver-v1.md) coexist with [LIBG2 v1](../../../spec/abi/libg2-v1.md) and
[LIBSCENE v1](../../../spec/abi/libscene-v1.md).

The interfaces share the [recording contract](#specialist-recording-contract).
LIBPP can also be used independently to produce program words.

| Library | First shared-frame interface |
| --- | --- |
| [LIBGFXCORE PP](../../../spec/abi/libgfxcore-pp-v1.md) | Program creation, resource bindings, band groups and draws |
| [LIBPP v1](../../../spec/abi/libpp-v1.md) | Optional instruction builder for applications and library authors |
| [LIBSCENE v2](../../../spec/abi/libscene-v2.md) | Resident tilemaps, sprites and prepared band draws |
| [LIBDRAW v1](../../../spec/abi/libdraw-v1.md) | Indexed rectangles, lines, copies, colour keys and mask expansion |
| [LIBTEXT v1](../../../spec/abi/libtext-v1.md) | Text runs, glyph caching and exportable mask views |

**CORE is the public graphics API. G2 is the immediate hardware driver.** A game
should be able to draw a tilemap, sprites, a scoreboard and a line of text in one
frame without assigning hardware slots or teaching one library about another.
An expert program can instead take over the device and use G2 directly.

## 1. The boundary

Today LIBSCENE opens a LIBG2 raw session, assigns slots, emits the pixel programs
and submits the frame. In that session `g2_submit` returns BUSY. A game wanting
both a pitch and a scoreboard must combine the commands itself, as the
[native Robo-Soccer renderer](../../../examples/lisp/robo-soccer/v2/display.c) does.

The new design gives one CORE context responsibility for the complete frame.
Libraries can cooperate through a surface handle and a frame even when their
authors have never seen each other's code.

```mermaid
flowchart TB
    app["Game or Lisp runtime"]
    app --> scene["LIBSCENE<br/>Maps and sprites"]
    app --> draw["LIBDRAW<br/>Shapes and transfers"]
    app --> text["LIBTEXT<br/>Layout and glyphs"]
    app --> fx["Effects or custom renderer"]
    assembler["Optional LIBPP<br/>Assemble FETCH and ALU pairs"] -. program words .-> fx
    scene --> core
    draw --> core
    text --> core
    fx --> core
    app --> core["LIBGFXCORE<br/>Resources, PP execution and frame order"]
    core --> driver["G2 driver<br/>Encode, write, upload and commit"]
    expert["Expert program<br/>Owns the working set"] -. direct access .-> driver
    driver --> cp["V2 command processor"]
    cp --> pp["Pixel processor"]
    cp --> transfers["Transfers"]
    pp --> memory["TRAM and VRAM"]
    transfers --> memory
    memory --> display["Display compositor"]
```

| Responsibility | Owner | Boundary |
| --- | --- | --- |
| Game state, update order, visual order | Application | Chooses the target and which libraries contribute |
| Layer order, culling, sprite animation, map edits | LIBSCENE | Retains scene data and submits prepared draws to a frame |
| Rectangles, lines, copies, fills, expansion | LIBDRAW | Records operations on CORE surface views |
| Font selection, layout, glyph cache | LIBTEXT | Exposes atlas views and records text draws |
| Effects and custom programs | Application or optional LIBFX | Declares input views, parameters and target |
| Instruction authoring | LIBPP or offline tools | Produces CPU arrays of versioned program words |
| Resource allocation, residency, lifetime, frame layout | CORE | Resolves handles, assigns slots, caches commands and orders work |
| Device encoding, MMIO, bank writes, transfers, commit protocol | G2 | Consumes resolved values and reports hardware results |
| Display ownership, lending, holds and epochs | Kernel | Keeps its device layer and existing ownership protocol |

LIBGFX retains the V1 compatibility path. Neither the kernel nor existing
LIBGFX programs acquire a dependency on CORE.

## 2. Two ways to use the driver

**Managed access.** A task opens one CORE context. CORE owns the device session,
working banks, allocation tables and submission history. Specialists borrow the
context, record work and return control. Only CORE commits and publishes fences.
The application can use CORE directly for operations a specialist does not expose.

**Direct access.** An expert task claims the device and calls G2 with resolved
addresses, slot indices, word counts and flags. The caller owns every range,
binding, lifetime, dependency and recovery decision. Bad values can overwrite
other descriptors or produce a refused frame. The driver offers no rollback.
Hardware validation cannot catch a valid write to the wrong address.

Choose one owner for a working set. An untracked G2 write during a CORE session
can invalidate cached descriptors and resource references. The first release
provides no live handoff between these modes. Existing task-level claim rules
still apply after a close.

| Check or action | CORE | G2 |
| --- | --- | --- |
| Handle generation, format, range and capacity | At creation or binding, again when invalidated | Trust resolved inputs |
| Expensive command diagnostics | Debug build | None |
| Resource use across frames | Track reads, writes and fences | No resource table |
| Ownership and graphics epoch | Track context state and report loss | Guard each device write span at execution time |
| Upload readiness and commit state | Choose when to wait or return BUSY | Perform the device protocol and return status |
| Device refusal | Report reason and failing command, retain dirty state | Read the hardware result |

The driver is immediate. It keeps the protocol state required to talk to the
device. It allocates no heap storage, walks no scene graph and performs no
automatic retries of invalid commands. Its fast paths take runs of words or
patches. A borrow can occur after CORE prepares a frame, so the
[guarded spans](../../../spec/abi/libg2-v1.md#guarded-spans) remain at the write.
Never hold interrupts off across a whole frame build.

## 3. Shared resources and surfaces

| CORE object | Meaning | Lifetime |
| --- | --- | --- |
| Context | Owning task, capabilities, epoch and allocation pools | Open to close |
| Resource | Storage in one address space with a size and generation | Explicit allocation to release |
| Surface view | Resource, byte offset, dimensions, stride, format and use | Borrows its resource |
| Program | Immutable PP code and derived input requirements | Reusable across bindings |
| Binding | Resolved views, program and editable parameter locations | Valid while its dependencies and device epoch match |
| Frame | Ordered contributions and target flips | Begin to submit or discard |
| Fence | An accepted submission in one context and epoch | Through completion or device loss |

Use opaque, generation-checked handles. A view costs metadata only. Two views
of one atlas may address different rectangles and still share storage. CORE
checks row bytes, alignment, stride, overflow and the last addressed byte
against the allocation. Packed formats also need a representable pixel origin.
Reject a view that cannot be encoded without copying. A view never changes
the underlying memory space or converts pixels.

CORE tracks aliases by backing allocation and byte range. Upload locks are
coarser and use the device's [VRAM page masks](../../../spec/devices/mmio-v14-upload.md#vram-pages-and-reference-masks).
An otherwise unrelated view on the same page can block an upload. Place mutable
atlases on separate pages when the application needs to update one while
another is in use.

The creator owns the resource. Passing a view grants use without transferring
ownership. Release returns BUSY while an open frame or in-flight use requires
the storage. Successful release invalidates dependent views and cached bindings.
Reusing the same address must never revive an old handle. Retire references
only once the relevant use has ended, including a previous repeating list that
can still start. Withdraw unused valid surface slots before commit because
the device inspects them even when no draw references them.

### Residency and capabilities

Query the [machine sizes](../../../spec/devices/mmio-v14.md#machine-parameters)
at open. A minimum device has 16 MiB VRAM, 64 KiB input TRAM, 16 KiB map RAM
and two 32 KiB output buffers. Output buffers are scratch space for band draws.
CORE reserves input and map extents explicitly. Exhaustion returns NO_SPACE
with the required and available capacity. The first implementation avoids
automatic eviction, hidden conversions and allocation inside the frame loop.

The application requests capabilities such as supported formats, sampling
modes, render target sizes and available memory. G2 supplies the device facts.
CORE owns the policy for choosing a supported path. A future second pixel
processor may change dispatch or cost estimates inside G2 and CORE. Preserve
draw order, dependencies, pixel results and fence meanings above that boundary.
The current device exposes no PP count register. This design sets neither a
future unit count nor a throughput multiplier.

For example, CORE can hand G2 a prepared band with its dependencies and
target. A driver for a machine that can run independent bands concurrently
may schedule them together if the hardware permits it. A later draw reading
their output must still see the completed stores. A custom program that embeds
device instructions must declare its required capabilities. CORE rejects an
unsupported ISA at program creation and rechecks support on restore. Portable
callers need never pick a PP.

## 4. Public API

The recording contract below defines the subset the specialists share.
The first implementation prepares commands during recording. Append and
patch operations are internal to CORE and its specialists.

| Interface | Calls |
| --- | --- |
| CORE context and display | `core_open`, `core_caps`, `core_palette`, `core_restore`, `core_close` |
| Storage and views | `core_alloc`, `core_upload`, `core_view`, `core_backbuffer`, `core_release` |
| Preparation | `core_measure` |
| [Programmable pixels](../../../spec/abi/libgfxcore-pp-v1.md#interface) | `core_program`, `core_bind`, `core_bind_surface`, `core_bind_uniform`, `core_bind_remap`, `core_bind_rows`, `core_drop_binding`, `core_drop_program` |
| Band recording | `core_begin_bands`, `core_draw`, `core_end_bands` |
| Frame recording | `core_begin`, `core_load`, `core_store`, `core_discard` |
| Submission | `core_submit`, `core_wait`, `core_status` |
| G2 operations | Encode a command, write a slot or word run, patch a batch, upload bytes, commit, read status and wait |

### Specialist recording contract

The `<cons32_gfxcore.h>` includes `<cons32_device.h>` and declares
these shared types. Each handle occupies one 32-bit word. Zero is invalid.
The handle identifies its kind, owning context and generation through CORE's
tables. Copying a handle grants no ownership. The frame and fence tokens are
opaque. The first managed profile allows one live draft per context.

```c
typedef uint32_t CoreContext;
typedef uint32_t CoreView;
typedef uint32_t CoreFence;
typedef struct { uint32_t token; } CoreFrame;
typedef struct { int32_t x, y, w, h; } CoreRect;
typedef struct { uint32_t fg, bg, opaque, logic; } CoreInk;

#define CORE_STARTED 1u
#define CORE_PUBLISHED 2u

Cons32DeviceStatus core_subview(CoreContext ctx, CoreView parent,
                                CoreRect bounds, CoreView *out);
Cons32DeviceStatus core_drop_view(CoreContext ctx, CoreView view);
Cons32DeviceStatus core_begin(CoreContext ctx, CoreFrame *frame);
Cons32DeviceStatus core_discard(CoreFrame *frame);
Cons32DeviceStatus core_submit(CoreFrame *frame, CoreFence *fence);
Cons32DeviceStatus core_wait(CoreContext ctx, CoreFence fence,
                             uint32_t event, uint32_t timeout_ms);
Cons32DeviceStatus core_load(CoreFrame *frame, CoreView dst, CoreView src);
```

All signatures follow the [guest C calling convention](../../../spec/abi/c-calling-v1.md).
Records are word-aligned. Arrays and output pointers must span valid guest RAM
and have their element alignment. Required pointers cannot be NULL. A caller
keeps input memory stable through the call. Output fields change only on success.
Unless specified, inputs are copied or consumed before return. A managed call
from a different task, with an expired token or with a foreign handle is INVALID.
Status names below abbreviate `CONS32_DEVICE_*`.

- **Geometry.** Coordinates are pixels relative to a view's top left, X right
  and Y down. Rectangles exclude the right and bottom edges. A subview retains
  the parent stride and display role and restricts access to its own extent.
  Strides and offsets are bytes. Check bounds before arithmetic can wrap.
  Raster and scene back roles resolve at STARTED. Front roles are read-only
  transfer sources. An ordinary offscreen target has no display role.
- **Subviews.** Create persistent subviews during setup. Require positive
  bounds wholly inside the parent and a byte-aligned origin. A subview inherits
  format, memory space and access rights. Dropping a subview releases its
  metadata only and returns BUSY while pinned or while it has children.
  Neither call accepts a draft-local borrowed mask as its view argument.
  Use source coordinates to select unaligned bits within such a mask.
- **Ink.** Both colours are 0–255 palette indices. A set bit supplies `fg`.
  A clear bit supplies `bg` if `opaque` is 1, or skips the pixel if it is 0.
  Other opacity values are INVALID. Logic modes 0–3 mean replace, XOR, AND
  and OR respectively. Every participating library uses this definition.
- **Begin and append.** Begin returns BUSY if a draft is open. Each recording
  call appends one complete ordered contribution or leaves the draft unchanged.
  CORE reserves all required words, descriptors, scratch and references
  together. NO_SPACE identifies an exhausted budget through `core_status`.
  Specialists neither flush nor wait for room. Clipped or empty operations
  succeed without touching the target or requesting a flip.
- **Dependencies.** Each contribution declares source views, destination views,
  read-modify-write uses, required state, and any upload or conversion. CORE
  checks aliases and orders producers before consumers. A LOAD copies equal
  row byte counts and equal heights from VRAM to input TRAM or map RAM,
  respecting both strides. The two views may describe the bytes differently.
  Mismatched lengths, wrong spaces or unsupported uses are INVALID. A LOAD
  never converts pixel values. A later draw may consume it in the same frame.
- **Capture.** Scalar values are captured at append. A specialist may freeze
  an object until submission or discard where its spec says so. CORE pins
  referenced storage at append. An accepted frame inherits the pins until
  publication. A device operation recorded later in that frame can overwrite
  a view in order. An external upload or release that conflicts returns BUSY.
  Recording never uploads, commits or changes visible pixels.
- **End.** A successful submit consumes the draft, invalidates its token and
  returns one fence. A failed submit returns no fence. Unless the epoch was
  lost, the draft stays open for discard. BUSY also permits retry without
  duplicating contributions. Discard cancels provisional references and
  freezes, leaving application edits intact. It cannot undo staging writes
  made during a failed submit. A discarded upload cannot mark data resident.
- **Wait and loss.** Events `CORE_STARTED` (1) and `CORE_PUBLISHED` (2)
  select the milestones in section 6. Zero timeout polls, `0xffffffffu`
  waits indefinitely. An unsatisfied poll or expired finite wait returns
  PENDING. A required sleep with interrupts masked returns BUSY. CONFLICT
  suspends device access. LOST cancels the draft, releases its freezes and
  invalidates device views, residency, prepared bindings and fences. On
  successful restore the context and CPU-owned specialist objects survive.
  Recreate device views and rebind or repopulate them before reuse.

### Programming the pixel processor

Use CORE directly to draw with custom PP code. At setup, create a program
from a constant array or [LIBPP builder](../../../spec/abi/libpp-v1.md#keyed-texture).
Bind views and parameters once. At frame time change the required uniform
values and draw. CORE captures each revision, places the code and emits
the CP commands. G2 receives resolved writes through its usual fast path.

Use `core_begin_bands` for a new image or `scene_begin_bands` for a
world followed by custom overlays. Both end with `core_end_bands` before
transfers or submission. A game can also [replace a layer or sprite
program](../../../spec/abi/libscene-v2.md#custom-pixel-programs) while
retaining LIBSCENE's sprite edits and batching. A library of ready-made
effects could use these same calls. It needs no additional driver access.

### How specialists participate

CORE needs three kinds of recorded work. The shared implementation interface
accepts the following data. No specialist chooses physical slots or reaches
through CORE to G2.

| Kind | Producer | Inputs CORE must retain until emission |
| --- | --- | --- |
| Transfer | LIBDRAW, LIBTEXT, CORE | Operation, source and destination views, rectangles or endpoints, colours, logic and access modes |
| Prepared band draw | LIBSCENE or custom renderer | Binding, target, programs, input views, required state and changed parameter words |
| Upload before first use | LIBTEXT or an asset owner | Destination storage and byte ranges, source bytes or a frozen CPU copy, content revision |

At the first successful contribution from a stateful object, register that
object once with the draft. CORE reports acceptance with its fence, discard
or loss to the registered object. That outcome releases the freeze. Only
acceptance advances installed revisions. BUSY and refusal leave the draft
open. A later discard still delivers exactly one outcome. CORE retains the
storage references separately until they retire. These are internal hooks
between libraries, with no application callbacks inside driver guards.

For example, a scene contributes a prepared band draw. A panel adds a
transfer. A changed score adds an atlas upload and an expansion together.
If either reservation fails, append neither part of the score. The caller
can still discard the entire frame. An unchanged score needs only expansion.

### A shared frame

This sketch assumes a bound world, a prepared score run, a HUD rectangle
and a raster back view from the same context. The panel and score must be
redrawn over each new world, even if the glyphs are unchanged.

```c
Cons32DeviceStatus render_score(CoreContext ctx, CoreView screen, SceneId world,
                                CoreRect panel, TextRun score, CoreFence *fence)
{
    CoreFrame frame;
    CoreInk ink = {15, 0, 0, 0};
    Cons32DeviceStatus status = core_begin(ctx, &frame);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = scene_render(&frame, screen, world);
    if (status == CONS32_DEVICE_OK) {
        status = draw_fill(&frame, screen, panel, 0, 0);
    }
    if (status == CONS32_DEVICE_OK) {
        status = text_draw(&frame, screen, score, 16, 8, ink);
    }
    if (status == CONS32_DEVICE_OK) {
        status = core_submit(&frame, fence);
    }
    if (status != CONS32_DEVICE_OK && status != CONS32_DEVICE_LOST) {
        core_discard(&frame);
    }
    return status;
}
```

`screen` represents the raster back role. The device resolves the actual
page at frame start. CORE derives the flip mask from the written display
targets. An offscreen-only frame has no display flip.

The driver operations take resolved data. For example, a patch run
contains a count and an array of slot, word and value triples. CORE checks
the destination range when binding a sprite to its position word. Each move
then changes one packed value. G2 writes that run in bounded guarded spans
without looking up handles or rechecking each sprite. The driver has no
knowledge of what a position word represents.

## 5. Preparing and running a frame

**Prepare once.** Specialists describe ordered operations and the views they
read or write. CORE chooses the band layout, assigns descriptor ranges and
surface bindings, and passes resolved words to G2. Cache the resulting
list, an editable-word map and the dependencies needed to invalidate it.
Retain stable allocations when compatible. Cache keys include the target
layout, program, binding generations, operation order and device epoch.

**Edit per frame.** Scrolling, positions and compatible text changes update
data or parameters. Multiple edits to one word coalesce, with the last edit
winning. A change to the target dimensions, draw order, program or resource
layout invalidates the affected prepared work. Rebuild dependencies before
writing the bank. Avoid walking unchanged sprites or copying an unchanged
surface table. Cache the commands, then render the requested picture each frame.

**Compose in order.** Use one frame-wide allocation of list words, descriptor
slots and bindings. A specialist cannot assume that another left a particular
program, uniform or texture bound. Each contribution declares the state it
requires. CORE can omit a redundant bind only when it knows the current value.
Treat overlapping reads and writes as ordered, including through different
views. Insert a device FENCE where completion is required before a consumer.
That opcode orders device work. The returned CPU fence tracks the whole frame.

### Example A · Scene, panel and text

```mermaid
sequenceDiagram
    participant A as Application
    participant C as CORE
    participant G as G2
    participant D as V2 device
    A->>C: Begin and append scene, panel and text in order
    C->>C: Resolve dependencies and check frame capacity
    C->>G: Install changed words and commit once
    G->>D: STOP, ONCE and COMMIT
    D-->>G: Validation result
    G-->>C: Accepted stamp or refusal
    C-->>A: Fence on acceptance
    D-->>A: STARTED via CORE wait
    Note over A,D: CPU prepares the next frame while the device renders
    D-->>A: PUBLISHED via CORE wait
```

For one full-width raster, run the scene's BANDS body first. Its opaque base
or backdrop defines every pixel because band buffers retain old data. After
ENDB, order the HUD fill and text EXPAND transfers over the completed raster.
Flip once. Drawing the HUD first would let the band stores overwrite it.
For a PP overlay, append the overlay draw inside the same band body when its
inputs are ready. Re-establish required state on replay because band state
carries across iterations.

For a game with a separate playfield, CORE can instead target the scene back
page and the raster back page in the same commit. The scene plane has a fixed
640-byte stride and a maximum size of 640 × 480. A 1024 × 768 world must
use the raster or a suitable offscreen surface. Leave an unchanged pair's
flip bit clear. A raster flip still needs complete contents on the back page.

### Example B · A font as a PP texture

LIBTEXT exposes a view of its glyphs. Ordinary text uses EXPAND from a 1 bpp
VRAM atlas. A wave effect needs a [TEX input](../../../spec/graphics/pixel-processor-v1.md#tex)
in 4 or 8 bpp input TRAM. The application requests the conversion explicitly.

```mermaid
flowchart LR
    a["1 bpp glyphs<br/>VRAM"] -->|EXPAND| b["8 bpp mask<br/>VRAM"]
    b -->|LOAD| c["8 bpp texture<br/>Input TRAM"]
    c -->|TEX| d["PP effect<br/>Band draw"]
    d -->|ENDB| e["Raster or offscreen<br/>VRAM"]
```

For a 128 × 16 strip, the packed source occupies 256 bytes. The expanded
copy needs 2,048 bytes in VRAM and the resident copy another 2,048 bytes
in input TRAM. Use a zero background and nonzero foreground for a keyed
mask. Order EXPAND before LOAD and LOAD before sampling. Convert only the
needed strip and reuse it until its content changes or residency is lost.
See the [title overlay](../../../spec/abi/libtext-v1.md#a-glyph-strip-for-the-pixel-processor)
for the call sequence. Report the conversion, transfer traffic and
resident bytes separately from the cost of the effect.

## 6. Submission contract and limits

The first CORE frame targets one device commit. Preflight against the
[command-list ISA](../../../spec/graphics/command-list-v1.md) before emission.

| Budget | V2 rule |
| --- | --- |
| List | 1,024 words including control flow and END |
| Descriptors | 256 slots of 16 words. Slot 0 describes the frame, 1–31 are surfaces, 32–255 hold other data. Subtract driver reservations before handing out ranges. |
| PP bindings | Eight surface bindings. A program has 1–16 instructions, each a pair of 32-bit words. |
| Band height | At most 1,024 rows. The row stride rounded up to four pixels times the row count must fit one output buffer. |
| Execution | At most 4,096 decoded commands including replay and 16,000,000 device edges |

At minimum output capacity, 640 × 480 takes ten bands of up to 51 rows.
1024 × 768 takes 24 bands of 32 rows. Include each replay when estimating
cost. A valid frame can still miss a 60 Hz interval. Return the measured or
estimated cost to the caller. Do not silently split a frame, drop sprites or
lower the resolution to meet a target.

1. Wait for the previous accepted frame to start before replacing its pending
   set. Otherwise COMMIT can discard it. With interrupts masked, return BUSY
   when a wait would require a blank.
2. Resolve uploads, respect page locks and drain required writes. Emit only
   the changed descriptors and list words under the driver guards.
3. Follow the [bank rotation protocol](../../../spec/devices/mmio-v14.md#bank-rotation-and-commit).
   The initial synchronous API settles the 5,120-edge copy window and checks
   PENDING before releasing STOP. Record the fence and resource references
   only on success. Asynchronous settlement is a separate design decision.
4. STARTED permits pipelining the next submission. PUBLISHED signals that
   rendering completed and the requested page flips took effect. A source in
   use can outlive STARTED. Never recycle storage based on STARTED alone.

| Condition | Required result |
| --- | --- |
| Invalid view or stale handle | INVALID before writing the affected commands |
| Frame exceeds a pool or device bound | NO_SPACE before commit, report the exhausted budget |
| Resource still in use or operation would block | BUSY, preserve caller ownership |
| Device refuses the encoded set | Return the device reason and command index, issue no fence, invalidate uncertain bank state |
| Another task has the display | CONFLICT, stop writes immediately |
| Graphics epoch changed | LOST, invalidate device contents, bindings and old fences |

Discarding a draft releases its provisional references. BUSY leaves the
draft available for retry or discard. A failed write can leave a partly
edited working bank. Reinstall affected state before retrying. A device
release can discard a pending set. A frame that has started still runs to
completion. After a
[hold or handover](../../../spec/abi/libg2-v1.md#holds-and-the-epoch), recover
the context, re-upload assets and rebuild from application-owned data.
The kernel keeps no snapshot of the game's pixels.

## 7. Migration and verification

1. **Separate G2.** Extract the trusted driver entry points behind a distinct
   interface. Preserve the existing `g2_*` signatures, release and debug
   guarantees and raw-list behavior for LIBG2 v1 callers. Never silently
   give an existing checked call the unchecked contract.
2. **Introduce CORE.** Implement the context, pools, view validation, binding
   and one-commit submission. Exercise the existing cached raw fixture through
   both routes with identical art, motion and timing boundaries.
3. **Expose programmable draws.** Check LIBPP words against Flux. Compare
   raw and CORE draws, then test two bindings of the same program and a
   keyed overlay sharing the existing band body.
4. **Port LIBSCENE.** Add a way to attach to a caller's context and record
   into its frame. Preserve the standalone entry points for existing users.
   Keep bulk position updates and avoid recompilation on movement.
5. **Extract drawing and text.** Move primitive and atlas policy into LIBDRAW
   and LIBTEXT. Run the mixed scene and HUD test, then the shared font example.
   Use the native Robo-Soccer duel for the first application comparison.
6. **Validate portability.** Exercise minimum and larger TRAM sizes. Test
   changed capability reports without adding hardware-generation branches
   to game code. A second PP and its hardware scheduling remain separate work.

### Evidence required before migration

The [13 December measurements](../../research/perf-log.md#bulk-sprite-moves-and-libg2-surface-tracking)
are comparison points for the existing stack. They do not measure CORE.
Run `PATH="/usr/bin:$PATH" make test-libscene` for pixel checks and
`PATH="/usr/bin:$PATH" make bench-libscene` for 120-frame samples.

| Existing workload | Guest edges per submit | Device edges at 640 × 480 | Device edges at 1024 × 768 |
| --- | ---: | ---: | ---: |
| Unchanged cached raw list | 8,394 | 108,149 | 262,935 |
| Cached raw, two scrolls and 16 moving sprites | 12,909 | 108,165 | 262,955 |
| LIBSCENE bulk, same motion | 15,277 | 108,165 | 262,955 |

At 16 MHz, 60 Hz allows about 266,667 edges. CPU and device work overlap.
The larger scene leaves about 3,712 device edges before adding a HUD.
Measure the mixed frame separately. Faster CPU submission alone cannot pay
for another full-screen PP pass.

- Compare published RGB against an independent reference at both resolutions.
  Check layer order, clipped overlays, one commit and the correct flip mask.
- Measure setup separately from unchanged, sparse and bulk edits. Report
  guest mean and peak edges, words written, device FRAME_COST, uploads,
  starts, publications, refusals and missed blanks. Compare the same binary
  inputs and resolution. Keep host wall time separate from guest timing.
- Verify aliasing, stale generations, page locks, exhaustion, refusal,
  invalidation after partial writes, interrupted ownership and recovery.
  Check that the previous frame remains protected when its bindings change.
- Verify the font path with exact mask pixels, zero conversion on reuse and
  a reload after an edit. Test capacity failure before any partial submission.

### Open implementation choices

Settle object names and versioned exports alongside the compatibility adapter.
Choose fixed pool sizes from measured guest RAM use. Benchmark the synchronous
path before deciding whether asynchronous commit settlement merits another
API. Physical DDR3 bandwidth and clock stalls require board measurements.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
