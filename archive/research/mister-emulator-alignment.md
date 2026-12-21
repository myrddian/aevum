<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Emulating the compact MiSTer machine

(Later: V2, the `--graphics v2` profile, became the only graphics hardware. `emulator_1` and `emulator_2` (once
called full V2) are obsolete simulator profiles, and "compact" here means V2. See
[ADR 0059](../adr/0059-hardware-canonical-v2.md).)

The target is CONS-32 build 51, local source revision `792bd08b`, 15 December 2026.
[ADR 0059](../adr/0059-hardware-canonical-v2.md) makes V2 the default for the C17 emulator's Odin hosts. Select `--graphics
emulator_2` for the second historical emulator. The [V2 specification](../../spec/devices/mister-compact-v2.md)
and the RTL at that revision define the target. The [port inventory](../../fpga/mister/compact-ports.md)
records the device boundaries.

**Start with a reproducible failure.** Boot the same unmodified guest
on both machines. Read rows 4–7 of the letter A as a word at `F0059414`.
The graphics port must report refusal 1 and the CPU must receive
`FFFFFFFF`. LOGO's labels then become solid rectangles.
Giving the emulator a convenient font at this address hides a real hardware
compatibility issue. Fix the guest separately and verify that both machines
then draw legible labels.

Build 52 changes scheduling and scanout buffering. Keep its performance
measurements separate until verified on the board. The experimental packed
VRAM COPY, second PP, 96 KiB input cache, dedicated stencil, MMU and wide CPU
multiply are outside this baseline. Pin source and image hashes with each run.

### Reproducible test inputs

The following SHA-256 values identify the baseline. The shell disk is
the clean build output. Preserve a copy before guest writes. The running
board used a writable demo disk, whose contents can subsequently change.

| Input | SHA-256 |
| --- | --- |
| MiSTer core 51 | `49081e361637a8ea3c41467faab627501a6a4226861a40c00ee2099b9ae2d914` |
| `build/kernel.c32n` | `bb07867bceeb41531e7a71ec29c5f8aca16318ae1c1b1e10adf7fc932f6ccff0` |
| `build/native-stack-v6.c32u` | `e0fdf0b3a4576600fb8b84e7cbaa842a7c70d59c56b52455869e9977466a8d3f` |
| `build/shell.img` | `424c86e73a35e069c7978c66e1b56648d46ffffb61de30be667d4704d898b5c3` |
| Original `build/programs/LOGO` | `0094b0545b0e0c664f7b32c40f539963ea2df2f435986b857bb3be08fd5dd050` |

## Machine identity and scope

[ADR 0050](../adr/0050-mister-compact-v2.md) preserves V1 and full V2.
The existing [minimum V2 configuration](../../simulator/machine/config.odin)
happens to have the right memory sizes. It selects bus contract 9 and full
V2 semantics. It cannot identify the compact machine by size alone.

| Guest observation after initialization | Compact 51 | Existing full V2 |
| --- | --- | --- |
| SYSTEM_FEATURES at `F005E018` | 8 | 15 with bus contract 9 |
| GFX_VERSION at `F005C300` | 2 | 2 |
| GFX_STATUS at `F005C308`, bit 10 | 1, inline execution checks | 0, preflight |
| CPU font window at `F0059000` | Refused | Readable and writable |
| Display | One indexed raster with palette Copper, separate console | Extended scene, glyph and region controls |
| Output band capacity | 32 KiB **each**, 64 KiB total | Configurable per bank |
| List engines and sample store | Two banks, 12 PCM voices, 256 KiB | Four channels, eight PCM voices, 2 MiB |

Follow the kernel probe order. Check that IRQ enable bit 8 sticks, restore
the prior enables and then read SYSTEM_FEATURES. Bit 3 identifies V2.
Use [CONS32_COMPACT_PROFILE](../../compiler/runtime/include/cons32_compact.h)
with the full feature value and inline bit. Setting only the inline bit in
a reference machine is useful for a targeted experiment but leaves other
software on the full sound and list ABI.

## CPU, memory and time

* Use the [native v6](../../spec/isa/native-v6.md) guest and its downloaded
  microcode. The [ALU](../../fpga/processor/compact/cons32_alu.sv) has
  variable shifts and returns the low 32 bits of multiply.
* One 16 MHz CPU period spans four 64 MHz graphics clocks and eight 128 MHz
  memory-controller clocks. The physical x16 SDRAM interface runs at
  64 MHz. The startup video clock is 25.6 MHz. Advance devices in guest
  time, independently of the host renderer and wall clock.
* CPU and list byte addresses remain 32 bits. Main RAM spans
  `00000000–00FFFFFF`. The optional 128 KiB ROM occupies
  `FFFE0000–FFFFFFFF`. VRAM is a separate 16 MiB DDR allocation with
  local 24-bit byte offsets. Guest CPU loads and stores cannot directly
  address that allocation or the scaler buffers.
* Model the [SDRAM endpoint](../../fpga/memory/compact/cons32_sdram.sv)
  with a single ordered reply. The two BL1 column operations supply low
  and high halfwords in order, with byte masks on writes. A cancelled
  write has no effect. The 8 KiB write-through main RAM cache can hit
  with one wait. Refresh, a miss and PCM service can delay READY. Test
  `11223344`, masked writes, distinct consecutive words and a DMA write
  followed by a CPU fetch. See [ADR 0057](../adr/0057-sdram-columns.md).
* The [machine wrapper](../../fpga/mister/compact/cons32_machine.sv)
  waits once after machine reset for synchronized graphics initialization.
  Later graphics stalls only withhold completion of the selected request.
  Keep the audio clock and other device work advancing. A graphics error
  cannot trigger a machine reset. Use the registered request and reply
  path in [ADR 0053](../adr/0053-compact-isolation.md).

### Boot and reset

Capture the exact disk, native kernel image, optional ROM and microcode.
The shell test mounts a 32 MiB image, loads the native image, then loads
microcode. Compare the first text output, mount, prompt and `ver` response.
A full image reload restores the boot payload. A warm reset preserves RAM
and restarts the loaded microcode. After relocation the [kernel](../../kernel/boot.c)
overwrites the first 4 KiB with `FFFFFFFF` trap instructions. Restarting
at zero can therefore stop before the first character. Replacing only
that page with its post-boot bytes reproduced the stop in integrated RTL.
This is a controlled reproduction of the blank display symptom. Keep
“warm reset” and “reload boot images” distinct in the host.

## Shared bus and observable MMIO

Addresses and offsets below are hexadecimal. Ranges include the last
byte. A bus beat carries a word-aligned address, four lane bits and 32
data bits. Distinguish a waiting transfer, completed success, completed
refusal with reason, and a bus fault. A blocked request must retain its
payload. Commit side effects once, on acceptance.

### System endpoints

| Address | Build 51 behavior |
| --- | --- |
| `F0051000/04/08` | Input count, pop, dropped. A 32-word FIFO accepts a push during a simultaneous full pop. The dropped count saturates. |
| `F0052000/10` | Two timer bases. Period, remaining, expiry at offsets 0, 4, 8. |
| `F0054000–F00541FF` | 512-byte disk buffer. LBA, status, command, sectors at `F0054200/04/08/0C`. Up to 65,536 mounted sectors. Preserve variable completion and media errors. |
| `F0055000` | No compact mailbox endpoint. Do not carry over the reference mailbox. |
| `F0056000/04/08` | MODE, CURSOR, STYLE. Mode 0 selects graphics, other low-two-bit values select the startup console. |
| `F0057000–F00582BF` | 80 × 30 character/attribute cells. Display white glyphs on black using the console's private 8 × 16 ROM. Attributes, cursor and style retain readback only. |
| `F005A000/04/08` | IRQ pending, enable, acknowledge. An event wins over same-edge acknowledge. |
| `F005B000–F005BFFF` | Sound endpoint with a sparse register map, described below. |
| `F005D000` | RAM size in bytes, `01000000`. |
| `F005E018` | Read-only feature word, 8. |
| `F005E100/180` | CPU-local list register bank bases, described below. |

[System I/O](../../fpga/io/compact/cons32_system_io.sv),
[disk](../../fpga/io/cons32_disk.sv) and [IRQ](../../fpga/io/compact/cons32_irq.sv)
define the individual decoders. IRQ bits 0 and 1 are timers, 2 input,
3 disk, 5 sound, 6 blank, 8 lists, 9 start and 10 publication. Bits 4
and 7 have no event source. Simulate the [input FIFO](../../fpga/io/cons32_input_fifo.sv)
and event words. Keyboard has priority over mouse, then gamepad. The
[mouse](../../fpga/io/cons32_mouse.sv) accumulates relative motion from
(0,0) and clamps to x=0–639 and y=0–479 even in wide mode. Preserve this
limitation in compatibility tests. Button events use the last position.

### Graphics endpoint

Use [vr_control](../../fpga/graphic/compact/vr_control.sv) for selection
and [cons32_video_port](../../fpga/graphic/compact/cons32_video_port.sv)
for the returned data and fault. Decode through this profile **before**
generic font, scene, list staging or graphics-window handling.

| Address | Meaning |
| --- | --- |
| `F0050000–F00503FF` | 256 palette words. RGB uses low 24 bits. |
| `F005C008/010` | Frame counter and resolution selector, 0 for 640 × 480 or 1 for 1024 × 768. |
| `F005C09C/0A0/0B0` | Copper selection, Copper status, write 1 to GRAPHICS_RELEASE. |
| `F005C300/304/308/30C` | Version, CONTROL, STATUS, write 1 to COMMIT. CONTROL resets to STOP=1. Initial STATUS is `00000400`. |
| `F005C310/314/31C` | Commit sequence, result, active frame commit ID. Result code in bits 3–0 and command index in bits 25–16. |
| `F005C320/324/33C` | Started count, published count, published commit ID. |
| `F005C318/328/32C` | Read zero. Keep host profiling estimates outside the guest registers. |
| `F005C330/334` | Commit and upload refusal counters. |
| `F005C340/344/348/34C/350/354` | Upload destination, byte length, control, status, bytes remaining, FIFO level. |
| `F005C360/364/368/36C` | Input, map, per-band and VRAM byte sizes, respectively 65,536, 16,384, 32,768 and 16,777,216. |
| `F0258000–F025BFFF` | Two 8 KiB Copper banks. Live enabled bank writes are locked. |
| `F0260000–F0263FFF` | Editable descriptor bank, 256 records of 64 bytes. |
| `F0264000–F0264FFF` | Editable command list, 1,024 words. |
| `F0270000–F027FFFF` | Write-only upload aperture. Each accepted full word advances the open transfer. |

| Decoded retired ranges | Response on an aligned ordinary access |
| --- | --- |
| `F0059000–F0059FFF` | Direction refusal 1, including font reads. |
| `F005C080–F005C08F`, `F005C0F0–F005C0F7`, `F005C200–F005C2FB` | Direction refusal 1. |
| `F0252000–F02523FF`, `F0254000–F0257FFF` | Direction refusal 1. |
| `F02A0000–F02ABFFF`, `F02B0000–F02B7FFF` | Direction refusal 1. |
| `F005E800–F005ED1F` | Locked refusal 6. The full list staging page must not intercept it. |

Memory ports accept masks 1, 2, 4, 8, 3, C and F. Registers and FIFO
require F. Match the RTL precedence for retired ranges, width (2),
direction (1), bad value (3), frozen or busy (4), sealed upload (7)
and active Copper bank (6). A full FIFO waits. For a selected refusal
return FF in each requested read byte and zero elsewhere. The port
raises fault on malformed command 3, misaligned address or zero lanes
when refused. Separately, an unselected address continues through system
decode. Unmapped F0 addresses incur the probe wait then fault. In
particular the graphics decoder leaves `F005A000` to the IRQ controller.

Replay the [54 measured transactions](../../fpga/test/compact/mister-compact-probes.csv) in order
using the [RTL probe](../../fpga/test/compact/profile_probe.sv). Address,
lanes and data are hexadecimal. Commands 1, 2 and 3 mean read, write and
invalid. A dash skips an undefined field. `port_edges` counts CPU rising
edges through READY at the **video port**. A basic register takes two
edges there and a palette or edit-memory access takes three when idle. The upstream machine adds
two graphics MMIO waits. Check both boundaries independently.

## Graphics behavior the emulator must reproduce

### Submission, ownership and errors

The [compact CP](../../fpga/graphic/compact/cons32_cp.sv) has **one walker**.
The [full C path](../../hardware/devices/gfx2_commit.c) preflights a list
after a 5,120-edge window. Substituting that path changes which writes
survive a bad command, when software can edit a bank, and which IRQ fires.

1. A successful COMMIT increments the sequence and freezes the edit slot.
   The controller registers dispatch for the next graphics edge. The two
   physical slots each hold 5,120 words. On switching slots the [store](../../fpga/graphic/compact/cp_store.sv)
   inherits untouched words in the background. Reads see inherited data
   even before the copy reaches them. Preserve byte edits and stalls.
2. The walker checks the frame and 31 surface descriptors before fetching
   instructions. Frame words 0 and 1 hold page bases. Word 5 accepts
   RASTER_VALID and FLIP_RASTER only (mask `11`), with flip requiring a
   valid pair. Words 2–4 are inert. Words 6–15 must be zero. Check word
   alignment and bounds on both base fields even when RASTER_VALID is
   clear. Check non-overlap for a valid pair. Reserve 786,432 bytes per
   page even for 640 × 480. See the [frame checks](../../fpga/graphic/compact/cp_descriptors.svh). Apply the [surface checks](../../fpga/graphic/compact/surface.sv)
   and collect 64 KiB page locks. A metadata refusal happens before START.
3. STATUS bits 5–4 hold NONE, VALIDATING, PENDING or REFUSED (0–3).
   STOP holds pending work. ONCE sets STOP after launch. Respect upload
   conflict deferral (bit 8). Launch updates FRAME_COMMIT, STARTED and
   IRQ 9. Bits 1–0 identify idle, running or completed presentation
   (0–2). Some starts must still wait for the prior page flip before issue.
4. Decode and execute in order. Preserve the [command encoding](../../spec/graphics/command-list-v1.md)
   and [RTL checks](../../fpga/graphic/compact/cp_dispatch.svh) including
   1,024-word bounds, 4,096 instruction budget, four call levels and two
   loop levels. Executed STORE (`31`) gets TRANSFER code 7 after header
   and slot checks. A taken SKIPZ may skip that one-word command. LOAD,
   MOVE, VRAM blits and automatic ENDB export remain available under
   [ADR 0058](../adr/0058-compact-band-output.md).
5. A bad opcode or operand can fail **after** STARTED. Keep earlier
   writes. Set LIST_ERROR (bit 9), record the code and index, stop replay,
   discard younger pending work and suppress publication of this result.
   An older successful result may still publish. Match PUBLISHED_COMMIT
   before treating the active failure as a failed wait. Ordinary list
   errors permit recovery. An engine fault (code 10) parks the CP until
   reset. Release clears the visible error but COMMIT and edits stay busy
   after a terminal engine fault.
6. END and FENCE wait for accepted issues and outstanding work to drain.
   Store one completed result. At eligible blank publish the saved result
   first, or a same-edge completion if the latch was empty. Preserve the
   completed ID, advance PUBLISHED and IRQ 10 even without a flip, and
   toggle front (bit 12) only on a valid flip. Allow implicit replay at
   blank under the controller's eligibility rules. GRAPHICS_RELEASE stops
   replay, cancels pending work, requests Copper disable and aborts an
   open upload. A list failure alone does not write Copper registers.

### PP, TRAM and writes

* One four-lane SIMD engine executes 1–16 paired FETCH32 and ALU32 words.
  Match the [instruction semantics](../../spec/graphics/pixel-processor-v1.md),
  zeroed fresh groups, same-word forwarding, predicate and coverage masks,
  coordinate arithmetic and program order. Keep TEX, TILE and SPR sampling.
  Sampling tile and sprite data in a shader does not create a display plane.
  Read the band destination for DST programs. Recognized constant spans
  can clear directly. The [scoreboard](../../fpga/graphic/compact/cp_score.sv)
  allows up to eight outstanding groups or one row fetch. A blit may
  overlap if its read and write sets are safe. Include the registered
  issue in the accounting.
* The [managed cache](compact-v2-input-cache.md) shares 64 KiB with explicit
  input scratch. Each VRAM byte selects tag [23:15], set [14:9], sector
  [8:7] and offset [6:0]. There are 64 sets × 2 ways × 512 bytes with LRU
  per set and four valid sectors per line. Managed texture, map and row
  requests share the tags. Refill one 128-byte sector, combine same-sector
  lanes, split crossings and invalidate on committed VRAM writes. Explicit
  input writes reserve physical lines until reset. Zero untouched bytes on
  first claim. Bypass if both ways are reserved. Explicit map RAM is
  separate at 16 KiB.
* The two 32 KiB output banks allow rendering and export to overlap when
  dependencies permit. Each four-pixel word has byte enables. ENDB packs
  two words into a 64-bit write, carrying partial bytes within the row and
  masking edges. Preserve row stride, short bands and overlap hazards.
  Replacement FILL also uses this writer. Ordinary COPY in 51 still reads
  a 128-byte source sector per pixel and writes one enabled byte. Preserve
  source keys, direction and required destination reads in logic modes.
  There is no verification read after a write.

### Upload, display and memory service

* OPEN (1) captures a word-aligned destination and nonzero aligned length
  within VRAM. STATUS bits 6–4 distinguish success (0), busy (1), checking
  (2), range (3) and locked pages (4). Preserve page ownership across
  pending, active and saved work. Final push or ABORT (2) enters DRAINING.
  A guest-visible 16-word level accounts for one pop per two active guest
  ticks while nonempty. The [physical drain](../../fpga/graphic/compact/vr_drain.sv)
  has 256 entries. FIFO level zero can precede IDLE. Hold locks until the
  last write reply. Do not write all bytes immediately at OPEN.
* Guest blank is nominally 60 Hz. The video port adds 3 per 16 MHz tick
  modulo 800,000. A busy scan holds a due blank. Keep guest publication
  and the later scaler switch separate. The [display](../../fpga/graphic/compact/linear_display.sv)
  reads the chosen indexed raster, applies palette changes and emits
  little-endian XRGB8888 to alternate buffers at board byte addresses
  `31000000` and `31400000`. Pitch is 2,560 or 4,096 bytes. Switch at
  scaler blank only after the last packet. Block conflicting writes on
  the capture edge and check both enabled halves against the registered
  displayed range during scan. Preserve graphics scan activity in text mode.
* [Copper](../../fpga/graphic/compact/stream_copper.sv) selection uses
  enable bit 0 and bank bit 1. Apply at blank on publication or while
  idle. Preserve the [palette snapshot and overrides](../../fpga/graphic/compact/vr_palette.sv).
  Each bank has 1,024 header/value pairs. Use
  `0x80000000 | ((0x100 + index) << 10) | row`, followed by RGB24.
  Rows must be nondecreasing and below 768, with up to eight moves per row
  and a zero pair terminator. Slot 1,023 must terminate if reached.
  A malformed pair stops the bank for the frame.
  Earlier moves stand. Report live selection, failed bit 8 and bad index
  in bits 25–16. A live-bank write returns reason 6.
* In 51 the [fabric](../../fpga/graphic/compact/vr_fabric.sv) rotates
  VIDEO, managed refill, BLIT and DRAIN by completed transaction. The
  [bridge](../../fpga/graphic/compact/vr_ddr_bridge.sv) issues 16-beat
  reads. A display packet occupies 16 writes and a reply. An export beat
  uses one write and one reply. Apply DDR busy and read-return delays per
  trace. A 640 × 480 scan reads 2,400 sectors and emits 9,600 packets.
  [Build 52 trials](compact-v2-ddr-arbitration.md) limit a blitter turn to
  32 successive writes, prefetch the next indexed sector and use eight
  packet slots. Select the policy by revision.

## Sequencer and sound

[Two CPU-local list banks](../../fpga/processor/compact/cons32_dual_cpu_port.sv)
share a bus. CPU demand wins before grant. Latch one complete word
transaction, retain ownership while stalled and alternate ready lists after
completion. Both masters use the same register endpoints. The CPU-local
bank decoder belongs to the arbiter. Only a completed, successful main
RAM store by a list snoops the CPU. A refused list transfer becomes an
endpoint failure, even where the CPU would receive a refusal.

* Banks at `F005E100` and `F005E180` accept full words. Offsets
  `00/04/08/0C` configure list address, pair count, descriptor address
  and descriptor count. `24` starts (1) or stops (2). `28/30/34/38/3C/40`
  expose status, events, write-one ACK, PC, progress and fault address.
  Both banks signal IRQ 8. Keep per-bank events until cleared or restarted.
* Implement the [six pair instructions](../../fpga/io/compact/cons32_compact_seq.sv)
  END=0, MOVE=1, COPY=3, SIGNAL=5, LOOP=6 and JUMP=7. MOVE writes its operand
  to `F0000000 | argument`. COPY uses a four-word descriptor with two byte
  addresses, word count and direction. Honour software admission limits
  of 8,191 pairs, 256 descriptors and one counted loop. Reproduce RTL
  truncation and failure behavior for invalid raw submissions. Do not add
  four-channel list guards, private PCM ingress, timed WAIT or a global
  pending register.
* The [audio endpoint](../../fpga/sound/compact/cons32_audio_endpoint.sv)
  serves the [compact register ABI](../../spec/devices/mister-compact-v2.md#sound).
  Use a private 256 KiB sample store. `F005B000/004` set the aligned byte
  cursor and transfer a word with one auto-increment on completion.
  Voice n begins at `F005B100 + 0x40*n`, n=0–11. START, inclusive END and
  CURRENT count sample points, including 16-bit mode. The voice offset
  `0C` is a hole. Model 16.16 step, interpolation, looping, ping-pong,
  filter, pan, ramps and queued boundary swaps. Preserve phase, direction,
  end and ramp IRQ status. Eight oscillators start at `F005B400`.
* The [scanner](../../fpga/sound/compact/gus12.sv) advances at 44.1 kHz
  using a 441/160,000 accumulator per CPU clock. Model sample bus
  arbitration, write ordering and output publication independently of
  graphics stalls. Compare signed stereo samples, pointer readback and
  IRQ edges. LIBSND's eight-channel allocation policy is a software choice.

## Porting order and acceptance gates

The following gates describe the original porting plan and the remaining
work. Functional checks cover CPU and DMA accesses, the 54 captured
port transactions, display publication, a two-pass offscreen texture,
and 512 RTL-derived stereo frames. The compact machine boots the shell.
RAILBALL reports that it could not publish the arena and ROBOMAZE reports
that the title display is unavailable. Both exit 1 in the emulator.
Physical memory contention and compact snapshots remain open.

1. **Select a machine explicitly.** The shared [host parser](../../simulator/machine/config_options.odin)
   selects the fixed profile by default or via `--graphics v2`. Keep
   `emulator_2` and `emulator_1` separate. See the [ABI amendment](../../spec/abi/c-odin-v22.md#v2-hardware-profile).
2. **Establish the decoder before booting the guest.** The CPU path in
   [machine_list.c](../../hardware/memory/machine_list.c) currently
   intercepts all CPU accesses to `F005Exxx`. Narrow compact interception
   to the two local banks and route features and retired staging through
   their actual owners. [list_control.c](../../hardware/cpu/list_control.c)
   currently advertises 15 on contract 9. Apply the same selection to
   [inspection](../../hardware/memory/machine_seq.c). Route compact
   register and window requests before [generic byte memory](../../hardware/devices/bus.c)
   and [full V2 windows](../../hardware/devices/gfx2_window.c). Use one
   decoder for reads, writes, wait classification and side-effect-free
   peek visibility. Peeks must never pop a FIFO or unlock a bank.
   Pass every CSV field and test CPU addresses `0005A004`, `F005A004`
   and `0105A004` for independent RAM, IRQ enable and a fault.
3. **Implement base I/O, lists and sound together.** A compact probe
   changes guest code paths immediately. Replace the [full list engine](../../hardware/cpu/list_engine.h)
   and [reference PCM layout](../../hardware/devices/sound_bus.c) only
   within this profile. Compare CPU and list writes to the same mapped
   address, stalled ownership, cancellation, failed transfer addresses,
   sample cursor wrap, signed samples, interpolation, loop reflection,
   ramps, swaps and IRQ acknowledgements. Verify warm reset and full
   reload separately. Boot to shell with the original disk and images.
4. **Match lists and pixels.** Branch [registers](../../hardware/devices/gfx2_registers.c),
   [commit](../../hardware/devices/gfx2_commit.c), [execution](../../hardware/devices/gfx2_frame.c),
   [upload](../../hardware/devices/gfx2_upload.c) and [display](../../hardware/devices/gfx2_compose.c)
   through the profile. Reuse verified PP arithmetic. Retain an execution
   cursor and pending writes so VRAM visibility, failure and retirement
   can occur at different times. Exercise bad metadata, a valid write
   followed by a bad command, skipped and executed STORE, terminal fault,
   FENCE, back-to-back flips, open upload at blank and a malformed Copper
   pair after a valid move. Compare IDs, reasons, IRQ edges, VRAM bytes
   and both scaled-output source buffers. No host-generated missing layers.
5. **Match clocks and contention.** The [reference cache](../../hardware/devices/gfx2_cache.c)
   uses 128-byte tags and the full frame path uses estimated work. Model
   shared sectors, issue credits, queues, arbitration and the physical
   drain above. Feed identical deterministic memory and scaler traces
   into RTL and C. Compare accepted requests, wait cycles, result validity,
   scan completion and image hashes. Disable [idle skipping](../../simulator/machine/bus_idle.odin)
   for compact until a skip agrees with stepping across every next event.
   A functionally correct model with approximate clocks must report that
   limitation when benchmarking.
6. **Round-trip in-flight state.** Existing [format v19](../../spec/snapshots/format-v19.md)
   cannot distinguish these two machines by sizes. Define a versioned
   snapshot extension before enabling compact saves. Cover the profile,
   pending bus owner, CP cursor, slots, queues, page locks, cache ownership,
   partial packets, display selection, list and sound phases and remaining
   external events. Restore during each stall and compare the continuation
   with an uninterrupted run. Reject mismatched restores without changing
   the running machine.

Use [compact bus tests](../../fpga/test/compact/bus.sh) and
[guest and cold boot](../../fpga/test/compact/test.sh) as RTL references.
Add the corresponding checks to the C component and Odin host suites.
Run the same probe and guest images under each host, including default
V2 and V1 regression runs. Record the first divergent edge and its owner,
address, command, lanes, data, READY, refusal, fault, frame and commit ID.
Use a common time origin and distinguish guest ticks from graphics clocks.

### Software compatibility cases

The following expected failures belong in tests of the original software.
Keep tests for repaired software beside them. An application exit code,
a library return and a bus refusal are three different observations.

| Program | Evidence and expected behavior | Guest work |
| --- | --- | --- |
| LOGO | [Text](../../system/gui/paint.HC) and [LABEL](../../system/logo/render.c) read refused font bytes. The turtle can still draw. The 4,096-byte RTL sweep returned FF on each selected lane. A guest replay produced 16,864 wrong pixels. | Use a shared software font accessor backed by `build/font8x16.h` on compact. A local 4 KiB font trial restored all 215,040 panel pixels in the guest replay. Test Book click at (156,30), F1, F2 and Ctrl+Q. |
| RAILBALL | Two board runs reported “Railball could not publish the arena.” and exit 1. Both captured buffers have solid score labels and no arena. [Tile setup](../../examples/railball/tiles.c) requests a scene palette after drawing the HUD. | Rasterize labels and draw tiles and sprites into the raster. |
| ROBOMAZE | [Title](../../examples/lisp/robo-maze/title-art.c) requires glyph cells. [Gameplay](../../examples/lisp/robo-maze/scene.c) requires scene palettes, maps and sprites. Source prediction. The captured console only lists this program. | Replace both title and playfield operations. |
| ROBOLISP | The board reported a Robo-Soccer screen-command error and exit 1. [Pitch setup](../../examples/lisp/robo-soccer/pitch.c) requests scene size. | Draw the pitch and overlays into raster memory. |
| DUEL | Exit 1 on the board. [V2 display setup](../../examples/lisp/robo-soccer/v2/display.c) requests a scene palette. | Replace scene bindings and check the first failing call again. |

The [scene](../../system/libgfx/scene_session.c),
[glyph](../../system/libgfx/glyphs.c) and [G2 palette](../../system/libg2/palette.c)
guards predict [UNAVAILABLE, −34](../../compiler/runtime/include/cons32_device.h)
for these unsupported operations in a valid compact session. The console
reported application exits. Instrument the guest call to verify the precise
return for each image. Restoring font bytes alone cannot implement a scene
or glyph plane. Keep software scene builders available when their output
uses supported raster commands.

### Compact guest regression checks

Run `make test-compact-games` to boot the shell with the current emulator
and exercise the repaired programs. These checks use the ordinary guest
binaries and the default V2 profile.

* LOGO uses [shared paint](../../system/gui/paint.HC) and its own LABEL
  drawing routine. Both select the [software font](../../system/include/software_font.h).
  The [guest test](../../tests/integration/compact_games.py) compares
  File and LABEL pixels to generated glyph rows, clicks Book at (156,30),
  checks the highlighted F2 and F1 menus, then exits with Ctrl+Q. In a
  separate capture, the complete initial 480 × 448 panel matched all
  215,040 pixels of both V1 and extended V2.
* [RAILBALL](../../examples/railball/raster.c) keeps the original 4-bit
  tiles, skater poses and 64 × 32 map in VRAM. The PP samples the rink at
  double size and draws keyed sprites in priority order. The game advances
  once per video refresh, including refreshes missed by the renderer.
  The [guest test](../../tests/integration/compact_games.py) checks the HUD,
  frame cadence, spoken faceoff, dash, shot, mute and return to the shell.
  Measure frame cadence separately on hardware.
* The [Robo Soccer checks](../../tests/integration/robo_soccer_compact.py)
  cover DUEL and ROBOLISP. The [maze checks](../../tests/integration/robo_maze_compact.py)
  exercise ROBOMAZE.

### Performance controls

Use [PP fill](../../fpga/test/compact/pp_fill.c) with a stopped list and
time release to retirement separately from publication. Sweep launch
offset after VIDEO_FRAME. In build 51 hardware trials at 640 × 480 the
median was 3.323 ms at 0–2 ms and 1.372 ms at 6–12 ms. Both solid and
gradient fills followed the same phase pattern. In a controlled RTL
replay with DDR busy low, the solid fill took 87,100 graphics clocks
without scanout, 193,576 with scanout and zero added read delay, and
213,696 with scanout and 16 extra read clocks. The delay is a model
input. It was never measured as a fixed physical DDR latency.

For a second control replay LOGO's original 480 × 448 COPY from `400000` to
`2E2850`, pitches 480 and 640. Expect 215,040 sector reads and 215,040
byte-masked writes in 51, or 26.25 MiB of source traffic for 210 KiB
of content. The no-scan RTL replay took 4,731,060 clocks at zero added
delay and 8,171,700 at 16 clocks. Exclude CPU rendering and upload from
this comparison. Pin the original list for this measurement because
[the V2 libraries](../../spec/abi/libgfx-v3-frames.md#v2-bitmap-copies)
now substitute a PP draw for eligible transfers.

In `make test-v2-copy` the same 640 × 384 bitmap through LIBGFX and LIBG2
measured 31,703,040 bytes of VRAM traffic and 1,351,685 frame cost edges
with the libraries from `6c489197`. The PP path measured 491,520 bytes and
77,627 edges in either library. These are emulator profile counters for the
copy frame. They exclude upload, guest setup and presentation waits.

For AFTERGLOW, COPBLIT and COPBLIT2 retain the same
binary, cues, palette program and run interval. Compare published frames
and output hashes alongside render time. A 60 Hz presentation limit can
hide a substantial difference in work per frame.
