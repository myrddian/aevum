<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 peripherals v14: Graphics V2

**Status:** Implemented. It specifies the device side of
[ADR 0038](../../archive/adr/0038-graphics-v2-contract.md). On the only current hardware, the [compact V2 profile](mister-compact-v2.md) narrows it.
Items marked *ruling* were decided by the writer and are listed under [Rulings](#rulings).

Peripherals v14 replaces the scene engine, the Blitter registers and the buffered rasters of
[v4](mmio-v4.md) to [v12](mmio-v12.md) with the Graphics V2 device. Every device outside graphics
keeps its [v13](mmio-v13.md) contract. [Bus memory v9](../bus/memory-v9.md) gives the address map.
This document has three companions:

- the [upload window](mmio-v14-upload.md), the only path from RAM to VRAM;
- the [command-list ISA](../graphics/command-list-v1.md), which defines the banks' contents, list
  validation and the frame cost C;
- the [pixel-processor ISA](../graphics/pixel-processor-v1.md).

All numbers are unsigned 32-bit little-endian words unless stated otherwise. Offsets are
hexadecimal. "The tick" is the video tick of an advancing edge, which runs after that edge's bus
transaction and CPU step, as in every earlier version.

The [compact MiSTer V2 profile](mister-compact-v2.md) defines a separately selected board implementation. Its inline command processor, single raster, startup console, PCM registers and two DMA banks have explicit exceptions to the reference machine below.

## Device selection

Until the cut-over in [ADR 0038 §7](../../archive/adr/0038-graphics-v2-contract.md#7-software-owner),
a machine configuration selects exactly one graphics device:

| Configuration | Bus | Peripherals | Graphics device |
| --- | --- | --- | --- |
| **V1** | [Bus memory v8](../bus/memory-v8.md) | [Peripherals v13](mmio-v13.md) | The V1 scene engine, Blitter and buffered rasters |
| **V2** | [Bus memory v9](../bus/memory-v9.md) | Peripherals v14, this document | The Graphics V2 device |

- **The selection is fixed for the life of a machine.** It is chosen when the machine is created and is recorded in snapshots. A snapshot is refused by a machine with the other selection.
- **Both devices are never present together,** because their address maps overlap.
- **Every device outside graphics** behaves identically under both selections.
- **Detection.** Bit 3 of [SYSTEM_FEATURES](mmio-v12-system.md) is 1 on a V2 machine and 0 on a V1 machine (*ruling R10*). libgfx reads it when a session opens and binds its V1 or V2 driver.
- **At the cut-over** the V1 selection is removed, and this document's contract becomes the only one.

## Frame timing profiles

[ADR 0038 §12](../../archive/adr/0038-graphics-v2-contract.md) distinguishes the implemented
C17 simulator from the completion-driven RTL design. For the RTL design, the following
rows override the cost fields and timing clauses below. The separate
[dispatch amendment](#dispatch-and-presentation) replaces the three-copy bank rotation
and VBlank start gate. Register access and upload safety checks still apply.

| Observation | Simulator | RTL |
| --- | --- | --- |
| COMMIT_COST, FRAME_COST, FRAME_REMAINING | Read the values defined below | Always read zero, including while RUNNING. Writes still receive Direction |
| Validation | Includes the [cost cap](../graphics/command-list-v1.md#validation) | No cost test. Keep all other checks and report the first applicable failure |
| Start | Latch C and initialise countdown | Enter RUNNING and issue work without a countdown |
| Completion, step 2 | At start + C or on release of the occupied presentation latch, whichever is later | First tick observing successful completion of the entire list, including outstanding writes |
| Publication | First eligible VBlank at or after completion | Same ordering, including completion on that tick |

On RTL, END stops issue. COMPLETE requires the PP and blitter to finish and the memory
interface to guarantee visibility of all frame writes to subsequent readers. An accepted
write still buffered without that guarantee keeps the frame RUNNING. A fault cannot
qualify a frame for publication. Never stop the guest clock to meet a predicted frame edge.

Reuse GFX_STATUS bits 1:0 and the existing interrupts. COMPLETE (2) records rendering
completion. Publication increments FRAME_PUBLISHED and raises source 10. Dispatch raises
source 9 independently. A poller can miss COMPLETE entirely. Wait for
publication using the fence and counter. No new interrupt or SIGNAL command is required.
Software that needs predictions must establish support before interpreting cost values.
The capability encoding is pending. No reserved bits are allocated by this draft.
Actual hardware timing is collected through the [host debug path](../../docs/fpga-and-verification.md#graphics-v2-frame-timing).

## Dispatch and presentation

[ADR 0038 §13](../../archive/adr/0038-graphics-v2-contract.md) applies to both timing profiles.
The simulator models one renderer, a producer slot and a completed presentation latch.

**Two list slots.** A and B each hold commands and descriptors. At most one executes.
The producer can fill the other slot while that list runs. For example, with A executing:

| Input | A after the event | B after the event | Display effect |
| --- | --- | --- | --- |
| CPU fills B | Executing | Writable | None |
| CPU commits B | Executing | Frozen for validation | None |
| B validates successfully | Executing | Queued | None |
| A completes successfully | Free for CPU writes | Selected for execution | A's completed result is eligible for presentation |
| CPU fills A again | Writable | Executing | None |

A VBlank inserted anywhere in this sequence leaves slot ownership unchanged. There is
no additional pending bank. With no writable slot, the producer waits or takes the
existing nonblocking busy path. Do not discard a queued list to accept a newer one.
Refusal returns the rejected slot to the producer without changing the running list.

**List flip.** After successful drain, capture the completed presentation information
and release the consumed slot. Select the queued successor on that edge if ready.
If the renderer becomes idle, check again when validation finishes, a blocking upload
drains or STOP clears. Explicit commits never wait for a blank to become eligible.
Expose slot availability
as persistent state so that a producer cannot miss a transient completion. Preserve
FRAME_COMMIT, FRAME_STARTED and IRQ 9 for actual starts. IRQ 10 is a publication event
and cannot serve as the producer's slot-free condition.

**Display flip.** Independently, at each VBlank, consume an eligible finished result
once, or retain the current display if none is ready. Use the saved submission identity,
resolved pages, display state and flip mask, even if the CPU has rewritten the slot.
Preserve publication accounting and IRQ 10, including no-flip publications. IRQ 6 marks
every blank. A completion on the blank is eligible that tick. Apply the bus transaction
first as in the baseline. Starting another list must never erase a ready result.

**Resource ownership.** Protect scanned and completed pages from premature writes and
uploads. A selected list may encounter backpressure on such a write. Releasing a page
can unblock a memory request without performing a list flip. STOP inhibits further
issue. A release must keep old writes and presentations from reaching a new owner's
display. Track published identity independently of the current executing slot.

## Machine parameters

Four read-only registers report the sizes of the graphics memories, as `RAM_SIZE` reports RAM
([v6](mmio-v6.md)). The values are fixed for the life of a machine. Reset sets them from the board,
and a snapshot records them.

| Register | Guaranteed minimum | Rule (*ruling R1*) |
| --- | ---: | --- |
| `TRAM_INPUT_SIZE` | 65,536 | Bytes of input TRAM. A power of two from 64 KiB to 1 MiB, in 4 equal banks |
| `TRAM_MAP_SIZE` | 16,384 | Bytes of map RAM. A power of two from 16 KiB to 256 KiB |
| `TRAM_OUTPUT_SIZE` | 32,768 | Bytes of **each** of the two output band buffers. A power of two from 32 KiB to 256 KiB |
| `VRAM_SIZE` | 16,777,216 | Bytes of VRAM. A power of two from 16 MiB to 256 MiB |

A program written for the minimum runs on every machine. The C17 model is configured with the
sizes of the machine it models.

The [managed surface bit](../graphics/command-list-v1.md#surface-descriptor)
selects VRAM-backed PP reads. Input and map sizes also set the capacities of
the two simulated caches. LOAD to a managed view is a hint. The simulator
accounts for [line fills](../graphics/command-list-v1.md#frame-cost) during
execution. RTL retains the completion-driven profile and zero cost registers.

## Register page

The Graphics V2 registers occupy `F005C300–F005C3FF`, which v11 left unmapped (*ruling R2*). They
take aligned full-word accesses in the peripheral window, with two-edge timing. Offsets are
relative to `F005C000`. An offset without an entry is unmapped and returns ERROR in both profiles.

| Offset | Register | Access | Reset | Meaning |
| --- | --- | --- | --- | --- |
| `300` | GFX_VERSION | R | 2 | Graphics contract version |
| `304` | GFX_CONTROL | R/W | 1 | Bit 0 STOP. Bit 1 ONCE. Bit 2 LOST_ACK and, in the emulator, bit 3 LOST_TEST: write-one strobes, read zero ([prototype](#device-lost-prototype)). Bits 31:4 reserved, written as zero |
| `308` | GFX_STATUS | R | 0 | See [Status](#status) |
| `30C` | COMMIT | W | — | Write 1 to commit the working banks |
| `310` | COMMIT_SEQ | R | 0 | Accepted commits since reset, modulo 2^32 |
| `314` | COMMIT_RESULT | R | 0 | Result of the last validated commit: code in bits 7:0, list word index in bits 25:16 |
| `318` | COMMIT_COST | R | 0 | Validation cost C of the last accepted list, before demand fills |
| `31C` | FRAME_COMMIT | R | 0 | The COMMIT_SEQ value of the active set |
| `320` | FRAME_STARTED | R | 0 | Frames started since reset, modulo 2^32 |
| `324` | FRAME_PUBLISHED | R | 0 | Frames published since reset, modulo 2^32 |
| `328` | FRAME_COST | R | 0 | Simulated frame cost including charged fills once effects run |
| `32C` | FRAME_REMAINING | R | 0 | Simulated work remaining. Zero while awaiting the presentation latch or when idle |
| `330` | COMMIT_REFUSALS | R | 0 | Commits refused by validation, modulo 2^32 |
| `334` | UPLOAD_REFUSALS | R | 0 | Upload opens refused, modulo 2^32 |
| `33C` | PUBLISHED_COMMIT | R | 0 | Commit stamp of the last published result, including no-flip results |
| `340–354` | Upload registers | — | — | See the [upload window](mmio-v14-upload.md#registers) |
| `360` | TRAM_INPUT_SIZE | R | board | See [Machine parameters](#machine-parameters) |
| `364` | TRAM_MAP_SIZE | R | board | |
| `368` | TRAM_OUTPUT_SIZE | R | board | |
| `36C` | VRAM_SIZE | R | board | |

`FRAME` at offset `008` keeps its v4 meaning: vertical blanks since reset.

### Status

| GFX_STATUS bits | Field |
| --- | --- |
| 1:0 | Frame state: 0 IDLE, 1 RUNNING, 2 COMPLETE |
| 5:4 | Commit state: 0 NONE, 1 VALIDATING, 2 PENDING, 3 REFUSED |
| 8 | DEFERRED: the last eligible dispatch was blocked by an unfinished upload |
| 11 | LOST: the device lost its state ([prototype](#device-lost-prototype)) |
| 12 | Raster front index, 0 or 1 |
| 13 | Scene front index, 0 or 1 |
| Others | Reserved, read zero |

The machine is *stopped* when STOP is set and the frame state is IDLE.

### Device LOST (prototype)

A prototype of [ADR 0070](../../archive/adr/0070-graphics-checks-in-software.md) decision 3. After
a severe fault the device resets its engines and sets LOST, bit 11, which stays set until a
write of GFX_CONTROL with bit 2, LOST_ACK, set. The strobes are not kept: GFX_CONTROL takes STOP
and ONCE from the same write. The C model has no severe fault of its own, so it never sets LOST
by itself; a write with bit 3, LOST_TEST, sets it, for software tests, and an acknowledgement in
the same write wins. In the model LOST changes nothing else. Software handles it as in
[kernel v15](../abi/kernel-v15.md#device-lost). On the compact profile bit 9 keeps its meaning,
LIST_ERROR.

### Refusals

Under the native v5.1 profile these rows extend the [v7 refusal table](mmio-v7.md). The legacy
profile observes ERROR on each.

| Condition | Reason |
| --- | --- |
| Any register in the page accessed with a proper partial lane mask | Width |
| A write to a read-only register, or a read of COMMIT | Direction |
| GFX_CONTROL write with any of bits 31:4 set | Value |
| COMMIT write of a value other than 1 | Value |
| COMMIT or working-bank write while VALIDATING or PENDING | Busy |
| COMMIT while LOST, on the compact prototype | Busy |

A refused access changes nothing. Upload refusals are in the
[upload document](mmio-v14-upload.md#refusals).

### Compact prototype: device LOST

**Prototype ([ADR 0070](../../archive/adr/0070-graphics-checks-in-software.md)).** The compact
RTL checks nothing before a frame starts. A COMMIT goes straight to PENDING, so commit states 1
VALIDATING and 3 REFUSED are not produced, and a run-time list error leaves the state NONE.
There are no upload locks, so DEFERRED reads zero. The display pair is read from slot 0 when
the frame starts.

An engine memory error, an upload drain fault or a scanout request or response error sets the
sticky LOST bit. The device then resets its own engines without clearing VRAM, drops the
running list, any saved result and any open upload, and stops replay. COMMIT and an upload OPEN
are refused while LOST. Scanout keeps the shown raster after an engine fault, and restarts on
VRAM 0 after a scanout fault. Entering LOST raises interrupt source 10 once, without a
publication. Software rebuilds its surfaces, writes GFX_CONTROL with bit 2 set to clear LOST,
and commits again without a machine reset. Bit 2 is a strobe that is not stored and does
nothing while LOST is clear. The C model implements only the status bit and its strobes, as
above, and the RTL refuses bit 3, LOST_TEST, with Value.

## Bank rotation and commit

The CPU sees one 4,096-byte list and one 16,384-byte descriptor bank at
`F0260000–F0264FFF`. The other slot holds the last dispatched set. Both reset to zero,
a valid END list. The commit state is the durable producer condition. NONE and REFUSED
allow edits. VALIDATING and PENDING freeze the producer slot. Reads still return its
bytes. A frozen write or another COMMIT receives Busy and changes no byte or stamp.

1. An accepted COMMIT on edge E increments COMMIT_SEQ and freezes both banks together.
2. The simulator keeps `BANK_COPY_EDGES = 5,120` as a validation window from E + 1 through
   E + 5,120. A working-bank access first presented inside it takes two wait edges,
   otherwise one. OPEN keeps its existing validation refusal. This timing does not
   prescribe a physical bank copier for RTL.
3. At the end of the window, validate the frozen list. Success sets PENDING, clears
   COMMIT_RESULT and records COMMIT_COST in simulation. Failure sets REFUSED, writes
   `code | (index << 16)` to COMMIT_RESULT, increments COMMIT_REFUSALS and preserves
   the previous cost. The rejected bytes are writable for repair. A release during the
   window discards the commit at window end without a validation result.
4. At dispatch the CPU gets a writable slot containing the just-submitted bytes. This
   preserves incremental descriptor edits, gate records and LIBG2 shadows. The simulator
   stores slots by role and copies the image at handoff. RTL can forward unchanged words
   or synchronise the released storage. Preserve the observable bytes and the handoff
   edge without inferring a 20 KiB combinational copy. The compact RTL synchronises the
   released bank in the background, and a queued commit starts only after that copy ends
   ([compact V2](mister-compact-v2.md#graphics-submission-and-errors)).

## Frame model

### Per-edge steps

The bus transaction precedes the tick. Only steps 4, 5 and 7 require a vertical blank.

1. Drain the upload FIFO if due.
2. Advance the renderer. In simulation the countdown reaches zero at dispatch + FRAME_COST.
   If the presentation latch is free, save descriptor 0 words 0–5 and FRAME_COMMIT,
   then mark COMPLETE. If occupied, hold RUNNING at zero until the result can drain.
3. Advance validation, including any result due on this edge.
4. On a blank latch the armed sequencer stage and ordinary display state. Latch the
   Display Copper selection when presenting a result or when the renderer is idle.
5. On a blank consume at most one saved result. Latch valid page pairs and scene size,
   toggling only selected front indices. Update PUBLISHED_COMMIT, increment
   FRAME_PUBLISHED and raise IRQ 10. A successor already running keeps its state.
   Otherwise return to IDLE. A held successor can now drain into the empty latch.
6. If STOP is clear and the renderer is free, select a PENDING list on **any edge**.
   With no queued successor, implicit persistent replay is eligible only at a blank
   with the renderer IDLE. An unfinished conflicting upload sets DEFERRED and leaves
   ownership unchanged. Otherwise clear DEFERRED, activate the selected list, set
   FRAME_COMMIT to its stamp, release the producer slot and enter RUNNING. Increment
   FRAME_STARTED, raise IRQ 9 and set STOP if ONCE is set. A replay retains its stamp.
7. On a blank count one refresh in FRAME and raise IRQ 6 even if no picture changed.

### Vertical-blank steps

Refresh stays at 60 Hz on the 16 MHz guest clock. At a blank with no result, keep
the current picture. A no-flip submission still earns one publication. This ordered
one-result latch has no pixel storage. It prevents both overwriting an earlier result
and publishing two frames on one blank.

The simulator normally applies memory effects atomically at dispatch. If a previous
flip is waiting, a successor naming the same display pair or a VRAM extent on either
of its 64 KiB page ranges defers its effect walk until step 5 releases the old front.
Resolve display roles against the new fronts then. The countdown runs from dispatch,
so the delay overlaps simulated work. This is an optimistic bound on real memory
service. The FPGA must stall an unsafe write and wait for actual drain. Unrelated
work can run while a picture waits. Software must respect the display reservation
when assigning raw VRAM addresses.

### Same-edge rules

A completion on the blank can publish on that edge. A validation ending on the same
edge can dispatch there. An accepted COMMIT begins validation and cannot dispatch yet.
A write of STOP inhibits dispatch immediately. GRAPHICS_RELEASE discards queued work
and stops new issue. Neither cancels accepted render work or a saved presentation.
A frozen write still sees Busy on the edge that releases its slot.

### Stopping

- **STOP** ends restarts. A frame in flight is not cancelled: it completes on its completion edge
  and is published at the following vertical blank. The machine is then stopped. Software waits
  for frame state IDLE before a mode change or before lending the screen.
- **ONCE** makes the next start set STOP, so a list runs exactly once. This serves work that must
  not repeat, such as an XOR blit (*ruling R7*).
- **While stopped**, the active set holds no upload locks, and the vertical-blank display latch
  runs on every vertical blank, so the display side behaves as in v12.
- **GRAPHICS_RELEASE** (offset `0B0`), in the bus transaction that writes it, also sets STOP,
  clears ONCE, discards a PENDING or REFUSED commit and aborts an open upload. During a copy
  window the commit is discarded when the window ends, without a result. A frame in flight still
  completes and is published.

### Interrupts

Interrupt source 9, FRAME_START, is set in step 6 of the tick that starts a frame (*ruling R6*).
Interrupt source 10, FRAME_PUBLISHED, is set in step 5 of the tick that publishes a frame
(*ruling R11*). PENDING, ENABLE and ACK widen to 11 bits, so `IRQ_MASK` becomes `7FF`. Sources 0
to 8 keep their rules. Source 7, BLIT, never rises in v14. Guest headers name the new bits
`CONS32_IRQ_FRAME_START` (`0x200`) and `CONS32_IRQ_FRAME_PUBLISHED` (`0x400`).

- **Every publication raises source 10**: one with no flip bit set, one of a frame that was in
  flight when STOP or GRAPHICS_RELEASE was written, and one of a restart of the same list.
  Nothing else raises it. Source 10 and FRAME_PUBLISHED change in the same tick, so after any
  tick the number of rises equals the increments of FRAME_PUBLISHED.
- **Order in a tick.** On a vertical-blank edge E that publishes frame n and starts frame
  n + 1, PENDING gains bit 10 in step 5, bit 9 in step 6 and bit 6 in step 7, all in the tick
  of E. An interrupt handler that runs after E sees all three.
- **Meaning for software.** IRQ 9 reports dispatch. Check the commit state for a writable
  slot even if a start was missed. IRQ 10 reports publication. Test PUBLISHED_COMMIT for
  a particular fence. FRAME_STARTED may be two ahead of FRAME_PUBLISHED.
- **Sticky, like every source.** PENDING bit 10 stays set until a 1 is written to ACK bit 10.
  It latches whether or not ENABLE bit 10 is set.
- **Same-edge rule.** The bus transaction of E precedes the tick of E. An ACK of bit 10
  written on E clears a rise from an earlier edge, and a publication on E then sets the bit
  again, so no rise is lost. An ENABLE write on E applies to the tick of E.
- **Reset** clears PENDING and ENABLE bit 10 with the rest.

This version exposes frame start, through source 9 and FRAME_STARTED, and publication, through
source 10 and FRAME_PUBLISHED. There is no mid-frame signal. Source 6 still marks every vertical
blank.

## V1 registers

The display side of the video device is unchanged. The V1 engines are replaced by command lists,
and their registers are retired (*ruling R8*). A retired offset is unmapped and returns ERROR in
both profiles.

| Offsets | Registers | v14 |
| --- | --- | --- |
| `008`, `010` | FRAME, RASTER | Kept. On a compact device with PP_CAPS bit 5, RASTER bit 1 selects the [true-colour raster](../graphics/pp-compute.md#true-colour-raster) |
| `080–090` | Presentation registers | Kept |
| `09C`, `0A0` | DISPLAY_COPPER and its status | Kept. The latch moves as step 4 states |
| `0B0` | GRAPHICS_RELEASE | Kept, with the effects under [Stopping](#stopping) |
| `0F0–0F8` | Glyph registers | Kept |
| `200–2FF` | Raster regions | Kept |
| `000`, `004`, `00C`, `014–024`, `040–07C` | Scene STATUS, SUBMIT, PUBLISHED, SCENE_SIZE, BACKDROP, sprite results and background registers | Retired. `DRAW`, `DRAWD` and uniforms replace them |
| `094`, `098` | SCENE_COPPER and its status | Retired. `ROWTAB` replaces the scene Copper. Its two banks stay mapped as plain memory |
| `0A4–0AC`, `0B4`, `0B8` | Buffered raster control, flip and flip counts | Retired. Publication replaces the flip |
| `0C0–0EC`, `100–110` | Blitter and queue registers | Retired. Transfer commands replace them |

**Composition.** `cons32_video_compose` stays the reference for the composed picture. Its steps are
those of v4, v10 and v11, with two changed sources:

- the raster index of pixel `(x, y)` is the VRAM byte at `raster_front + W × y + x`, where W is
  640 or 1,024 by RASTER bit 0 and `raster_front` is the displayed raster page. With RASTER bit 1
  set the pixel is instead the little-endian XRGB word at `raster_front + 4 × (W × y + x)`, shown
  without palette, Copper, regions or text plane, and each raster page holds 3,145,728 bytes;
- the scene pixel is the VRAM byte at `scene_front + 640 × y + x`, with the scene size recorded at
  publication.

The text plane, the key, the clip, the regions, the glyph plane and the Display Copper are
unchanged.

**Sequencer.** A GRAPHICS channel of [v12](mmio-v12.md#command-lists-and-authority) keeps these
endpoints: the inactive Display Copper bank, the glyph map and glyph RAM, the stage alias and
`DISPLAY_COPPER`. The tile, map, sprite, raster and scratch endpoints, `SCENE_COPPER`, scene
`SUBMIT` and the guarded Blitter kick no longer exist, and a list that names one fails as for any
unlisted target. The working banks and the upload window are not sequencer endpoints in this
version. WAIT mode 3, Blitter idle, is always true.

## Determinism

Simulation is deterministic for the selected configuration, initial state and inputs.
RTL memory service can change the completion edge and consequently which vertical blank
publishes the frame. Given that completion edge the same tick ordering applies. Stall counts,
memory latency and scanout underflow exist on the host debug path only. The
[guest clock-enable stall](../graphics/command-list-v1.md#the-guest-clock-enable-stall)
continues to cover the upload guarantees.

## Reset and device state

Reset sets GFX_CONTROL to 1, clears every counter and status field, zeroes both slots of
both banks, empties the upload FIFO, invalidates all cache tags and zeroes VRAM and TRAM.
Both front indices become 0. The
display bindings become raster pages at VRAM `00000000` and `000C0000` and scene pages at
`00180000` and `001CB000`, with scene size 640 × 480. A reset machine shows a black raster until
its first publication. The text plane needs no VRAM and works at once.

Snapshot contents are left to snapshot format v19.

## Rulings

| Ruling | Decision |
| --- | --- |
| R1 | Each TRAM region and VRAM is a power of two in size, with the stated upper limits. `VRAM_SIZE` is reported beside the three TRAM sizes, with a minimum of 16 MiB |
| R2 | The registers sit at `F005C300–F005C3FF` with the offsets in the table |
| R3 | `BANK_COPY_EDGES` is 5,120. The modelled wait is one extra wait edge on working-bank accesses during the window, which equals ROM timing and keeps the bus service proof. COMMIT and OPEN are refused during the window |
| R4 | A frozen set becomes eligible at validation end. A queued set cannot be replaced |
| R5 | Latch Display Copper on presentation or an idle blank, including presentation during a later render |
| R6 | The start interrupt is source 9 and rises at every frame start, including a restart of the same list |
| R7 | GFX_CONTROL has a ONCE bit beside STOP |
| R8 | The V1 scene, Blitter, queue and buffered-raster registers are retired from the V2 guest map. Until the cut-over, the V1 device remains available as the other machine selection, behind libgfx's V1 driver, and serves as the differential oracle |
| R9 | Reset display bindings and the zero-filled VRAM and TRAM are as stated under [Reset](#reset-and-device-state) |
| R10 | SYSTEM_FEATURES bit 3 reports the V2 device. The machine selection is fixed per machine and recorded in snapshots |
| R11 | The publication interrupt is source 10 and rises at every publication, in step 5, before the start of step 6 (owner, 2026-12-11) |

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
