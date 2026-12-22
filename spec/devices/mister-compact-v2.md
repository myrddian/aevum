<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 V2 on MiSTer

The MiSTer hardware defines V2. The default emulator implements this contract under [ADR 0059](../../archive/adr/0059-hardware-canonical-v2.md). It specializes [graphics v14](mmio-v14.md), [sequencer v12](mmio-v12.md) and sound. The reference machines keep their existing contracts. See [ADR 0050](../../archive/adr/0050-mister-compact-v2.md). All addresses below are hexadecimal guest byte addresses.

## Persistent surfaces

The [pixel compute extension](../graphics/pp-compute.md) specifies long programs,
bounded loops and numerical targets on capable compact devices.

A list describes work. The bytes written to a VRAM allocation persist
across submissions while the owner retains the allocation and its
contents. A surface descriptor describes a view of those bytes.
For an offscreen PP pass, use a writable 8 bpp VRAM view with role zero
and width at most 1,024 pixels. Keep it outside both declared raster
pages. Each raster page reserves 786,432 bytes even in 640 mode, and
3,145,728 bytes in true colour.
`BANDS` opens the target and `ENDB` stores the visible rows automatically.

For a second pass use a managed input view of the same allocation,
offset, dimensions and stride. Bind that view with `SURF` and sample
with `TEX`. In a raw command list `FENCE` between passes makes the
dependency explicit. Use a separate destination. Only a raster flip
changes the displayed page. The [regression](../../tests/components/gfx2_probes_test.c)
uses two different band heights and verifies the sampled pixels, row
padding and blank-time flip. A later list moves the same two-colour
image to (20, 10) without drawing its contents again.

A window manager can retain each window's last complete image this
way. Redraw damaged content into its own allocation, composite in
stacking order and track exposed rectangles separately for both
display pages. A cached window should include any text and frame
needed for movement. Capturing only visible screen pixels would lose
the parts covered by other windows.

## Identification and memory

The [build 73 experiment](../../archive/mister-builds/compact-73.md) retains the 32 MHz CPU
and CSC and 64 MHz graphics clocks. A related 96 MHz PLL output now drives
the controller and PCM service. SDRAM samples commands on the inverted
96 MHz clock. A line read uses four successive BL2 commands. A line write
uses eight single column commands. Each word is low half first. The final
command requests auto-precharge. This is a simulation candidate. The
[earlier BL1 schedule](../../archive/adr/0057-sdram-columns.md) remains the
reference for the 71b board design.

The [build 74 simulation](../../archive/mister-builds/compact-74.md) pairs an aligned
four-word RAM COPY read and write inside CSC. A completed line advances
progress by four after the CPU snoop. STOP serializes behind an accepted
line. Descriptor layout, direction, MMIO transfers and scalar edges retain
the [existing bus contract](../../fpga/mister/csc-io.md).

Machine reset comes from memory and loader startup, programming or a host
reset. The host reset input is pulse-stretched in the board wrapper.
A 40 ns assertion between CPU edges must still cause a warm reset.
Two CPU registers sample the stretched request before it can affect the
machine. The disk and user LEDs report independent status levels through
two 50 MHz stages and cannot affect machine state.

Graphics initialization holds CPU and list execution until the
first ready indication has passed through two guest clock registers.
Only machine reset rearms this interlock. A subsequent loss of graphics
readiness cannot reset a peripheral or restart the guest. Graphics
backpressure delays only a selected graphics access. PCM keeps running
throughout startup and graphics stalls. PCM read data is meaningful on completion only.

The [CSC](../../fpga/mister/csc-io.md) accepts one CPU or list transaction at a
time. CPU requests use physical byte addresses. A selected MMIO slot receives a
single strobe and a stable shared payload through completion. CPU replies are
registered. Wait for completion even when a RAM request starts at acceptance.
Refresh, PCM arbitration and a transfer already in progress can extend service.
A successful store commits once. Later reads observe it in order.

The CSC shares an 8 KiB write-through RAM cache across the CPU and both lists.
A RAM miss can fill four independently tagged words at once. The memory
controller can fetch one additional 16-byte line inside a 2 KiB stripe.
Writes invalidate a matching prediction. Each RAM COPY grant transfers
one word or four aligned words. A grouped store accounts for four words
of progress together after success. CPU instructions overlapping the
destination line are invalidated before the sequencer proceeds. The port
does not combine MMIO, boot writes or PCM into lines. The 16 MHz reference
emulator keeps its own bus timing.

The [compact board](../../archive/adr/0066-compact-csc.md) clocks graphics at 64 MHz and the CPU and CSC at 32 MHz. Main RAM holds 32 MiB at `00000000–01FFFFFF`. VRAM holds 16 MiB. The [physical SDRAM layout](../../fpga/mister/csc-io.md) places private PCM storage and ROM backing after main RAM. CPU addresses retain 32 bits through arbitration. A selected graphics endpoint uses a local 24-bit VRAM address. Input and map TRAM hold 64 and 16 KiB. Output TRAM has two 32 KiB banks.
The size register at `F005C368` reports one bank (32,768 bytes).

Guest time stays at 16 MHz ([ADR 0072](../../archive/adr/0072-machine-timebase.md)). The system
device keeps one 64-bit timebase that advances on every second CPU clock while the guest
runs. Both timers step with it. `RDCTX 15` and `16` read it in place of a CPU clock count.
It keeps advancing while DMA snoops or a stall hold the CPU. It stops while the guest is in
reset, parked by the supervisor, halted or faulted. One edge therefore lasts two CPU clocks.
The counter measures time, not CPU work.
See the [build 51 emulator alignment plan](../../archive/research/mister-emulator-alignment.md)
for the measured register replies and software compatibility cases.

The [managed cache](../../archive/research/compact-v2-input-cache.md)
shares the 64 KiB input store with explicit scratch. Its 128 lines form 64
two-way sets. The 512-byte line size and 128-byte demand transfers are
implementation details. Explicit writes reserve their physical lines until
reset. Managed reads still return VRAM data if both ways are reserved.

Probe IRQ enable bit 8 before accessing `F005E018` as in the kernel. SYSTEM_FEATURES reads 24. Bit 3 selects V2 and bit 4 reports the I/O adapter of [peripherals v15](mmio-v15.md). The three low bits advertise no disk copy, console copy or timed PCM service. V2 version at `F005C300` reads 2. STATUS bit 10 identifies the inline CP. The exact combination of SYSTEM_FEATURES = 24 and STATUS bit 10 identifies the V2 PCM and DMA layout. Use `CONS32_COMPACT_PROFILE(features)` only after probing. Bit 3 alone is insufficient.

## Graphics submission and errors

The producer fills the physical descriptor and list window at `F0260000` and `F0264000`. Set only RASTER_VALID and, on a flip, FLIP_RASTER. Reserved layout addresses for scene pages are inert. Scene-valid flags, scene roles and scene flips are unavailable. Write 1 to COMMIT at `F005C30C`. Keep the submitted bank unchanged while owned by hardware. After each start the device copies the running bank into the released one, 5,120 words at two graphics clocks each, so the next commit inherits every word it does not rewrite ([ADR 0038](../../archive/adr/0038-graphics-v2-contract.md) §13). Writes during the copy are kept. A queued commit starts only when the copy has ended, up to 10,240 graphics clocks (160 µs) after the previous start, as the C model holds it in VALIDATING until then. Retain the existing two-slot ordering and separate STARTED and PUBLISHED events.

| STATUS at F005C308 | Meaning |
|---|---|
| 1–0, 5–4, 8 | Frame state, commit state and deferred flag as in v14. The prototype produces commit states 0 and 2 only, and DEFERRED reads zero |
| 9 | List error for the active commit |
| 10 | One walker checks work as it executes |
| 11 | LOST, prototype. See below |
| 12 | Raster front page |

Software checks lists and descriptor ranges before submission. An accepted commit may start and subsequently fail. A failed frame is not published. Its earlier VRAM writes may persist. Read FRAME_COMMIT at `F005C31C` with STATUS. A matching failure completes an outstanding publication wait with INVALID. Check published stamps first because an older frame may still be awaiting presentation. Do not use a fixed difference between STARTED and PUBLISHED as a count of queued work. A new launch or release clears the error indication. Rebuild any affected surfaces before reuse.

The [V2 command set](../../archive/adr/0058-compact-band-output.md) keeps
`BANDS` (0x22) and `ENDB` (0x23). Each `ENDB` stores the current output bank
to the resolved target automatically. Software supplies no transfer descriptor
for this step. `LOAD` (0x30), `MOVE` (0x32) and VRAM blits (0x33–0x37) remain
available.

Executing an explicit `STORE` (0x31) raises the recoverable list error
TRANSFER (7) at its command word before any descriptor fetch or transfer
issue. The normal header, reserved immediate and slot checks take precedence.
A taken `SKIPZ` decodes and skips the one-word command without executing it.
[LIBGFXCORE](../abi/libgfxcore-v1.md#a-frame) rejects the request at recording
time. This restriction covers all scratch spaces, including input and map RAM.

The [graphics controller](../../archive/adr/0054-compact-graphics-dispatch.md)
accepts a command once on READY. Dispatch reaches the CP one graphics
clock later, before the next guest tick. An explicit GRAPHICS_RELEASE
stops replay, discards pending work, disables Copper through its
register interface and aborts the open upload. A failed list discards
pending work without writing Copper. A simultaneous control write
waits for the following tick.

The CP's one-word issue register counts as pending work through the
edge on which the selected engine accepts the word. This includes PP
configuration at a fence or list end. The CP reports completion only
after that acceptance and all outstanding operations have finished.

**Prototype (ADR 0070).** An engine fault loses the device instead of
needing a machine reset. The CP returns one error completion through the
usual 34-bit event and retirement handshake, and COMMIT_RESULT reports
code 10 (ENGINE) and the walker's word index at detection. An overlapping
PP or blitter request may belong to an earlier command. The controller
then sets [LOST](mmio-v14.md#compact-prototype-device-lost), resets the CP,
PP, blitter, scratch and drain engines, and drops replay. An upload drain
fault and a scanout fault do the same. A scanout fault also resets the
display pipeline. COMMIT returns Busy (reason 4) and OPEN returns result 1
until software writes GFX_CONTROL bit 2. Working-bank writes still succeed.
Ordinary list errors remain recoverable without reset.

Upload backpressure delays the addressed FIFO write. A busy scanout
holds a due blank until it can be accepted. Other graphics activity
continues in both cases. The architectural FIFO can reach level zero
while the physical drain is still writing VRAM. UPLOAD_STATUS stays
DRAINING until the bridge acknowledges the last DDR write. Poll IDLE for completion.

The DDR port accepts a write on a rising graphics clock with write
asserted and busy low. It must order later reads of those bytes after the
accepted write. The bridge replies on the next clock after a VRAM write
or the last beat of a 32-pixel framebuffer packet. Clear, upload, blit,
band output and framebuffer writes require no verification read. FENCE
waits for outstanding operations to retire. Display selection still waits
for scaler blank after the last packet. The port has no separate physical
write confirmation. See [the write contract](../../archive/research/compact-v2-band-writes.md#3-internal-bus-contract).

On the graphics edge that accepts a blank, the VRAM fabric defers
checked blitter and upload writes for that edge while the controller
captures the displayed base. From the next edge through scanout,
protection checks both enabled 32-bit halves against the registered display range. Reads and the
publication edge are unchanged. In true colour the registered range is the 3 MiB page the scaler
shows. Until the scaler takes a newly published page, at its next blank, protection covers the
page it showed before, so a picture already started cannot tear.

The kernel refuses GraphicsLend(1) and scene leases on this profile. A restoring owner can offer a [one-shot raster handoff](../abi/kernel-v14.md) without HOLD or a saved working bank. LIBG2 and LIBGFX open raster-only sessions. Text overlay, hardware regions, hardware glyphs and scene controls return UNAVAILABLE. Use raster text or blit a font bitmap from VRAM. Copper moves to other targets return INVALID. The reference V2 machine still supports the extended display controls.

## Display

One packed indexed raster at 640 × 480 or 1024 × 768 feeds a 256-entry palette. There is no separate scene, glyph plane or independent scroll region. The display reads VRAM, applies Copper palette changes and writes XRGB8888 to alternate MiSTer buffers. Physical framebuffer selection changes at scaler blank. Guest blank advances at 60 Hz of running guest time. IRQ bits 6, 9 and 10 report blank, start and publication.

When F005C370 bit 5 is set, RASTER at `F005C010` takes the values 0 to 3. Bit 0 keeps the resolution. Bit 1 selects the [true-colour raster](../graphics/pp-compute.md#true-colour-raster) of [ADR 0071](../../archive/adr/0071-true-colour-desktop.md). Larger values are refused with VALUE. In true colour the display composes nothing: at blank the controller drains, and the scaler reads the front raster page from VRAM `30000000` plus the page address as 32 bpp BGR. The scaler switches at its own blank when the page, size or format changed. Publication, the STARTED and PUBLISHED events and IRQ bits are unchanged. Writing RASTER 0 or 1 returns to the composed indexed display at the next blank.

Copper memory starts at `F0258000`. Each of two 8 KiB banks holds 1,024 pairs. Select enable in bit 0 and the bank in bit 1 of `F005C09C`. Edit the inactive bank. A pair has header `0x80000000 | ((0x100 + palette_index) << 10) | row` and a 24-bit RGB value. Use ascending or equal rows, at most eight moves per row, and terminate with two zero words. The last pair must allow termination. Unsupported moves or malformed ordering stop execution of that bank. Software owns list construction.

The startup console uses MODE, CURSOR and STYLE at `F0056000/4/8` and the 4,800-byte text window at `F0057000`. Mode zero selects graphics. Other modes select the 80 × 30 startup display. The mirror renders character bytes in white on black from the built-in 8 × 16 font. Attributes, cursor and style have register or RAM readback only. There is no text overlay or writable font memory.

The console ROM is private. Byte reads of the former font window
`F0059000–F0059FFF` receive direction refusal 1. For raster applications
the [software font accessor](../../system/include/software_font.h)
selects the same 4,096 bytes generated from [font art](../../assets/font8x16.txt)
and linked into the guest. [g2_font_read](../abi/libg2-v1.md#palette-and-display)
uses those bytes. Hardware glyph RAM remains unavailable.

## DMA

Both lists use the same 32-bit byte address space as the CPU, including
memory-mapped I/O. A grant presents a single full-word bus transaction.
The addressed device cannot distinguish a CPU write from a DMA write.
List ownership remains internal to arbitration and CPU store snooping.

The kernel owns both banks and runs checked sequencer jobs ([kernel v17](../abi/kernel-v17.md#sequencer-jobs), [ADR 0075](../../archive/adr/0075-sequencer-jobs-on-compact-dma.md)). A program that stores to START directly is terminated. The full machine's four-channel engine and its global pending register are absent.

The two independently started banks are at `F005E100` and `F005E180`. Use aligned full-word transfers. Offsets 00, 04, 08 and 0C select list base, pair count, descriptor base and descriptor count. Write 1 to 24 to launch or 2 to stop. Read 28 for status, 30 for events, 38 for PC, 3C for progress and 40 for the fault address. Acknowledge events at 34. Lists share IRQ 8. The CPU has priority. A stalled transfer retains ownership. Ready lists alternate on completed words.

Each instruction uses two words. Bits 31–28 of the first encode END 0, MOVE 1, COPY 3, SIGNAL 5, LOOP 6 or JUMP 7. Other opcodes fail. Supply checked aligned pointers, valid targets and nonzero lengths. There is no timed WAIT, graphics takeover or private PCM ingress. Use the ordinary disk and console registers.

Each instruction has a four-bit opcode in bits 31–28, a 28-bit argument and a second word. MOVE writes that word to `F0000000 | argument`. COPY selects descriptor 0–255 with the argument. A zero second word advances both addresses and works on all revisions. The four descriptor words are two byte addresses, a 19-bit word count and a direction bit. Direction 1 exchanges source and destination. SIGNAL sets one of the low sixteen event bits by index. JUMP and LOOP take a pair index in the second word. LOOP uses the low 16 argument bits as a pass count. Use one counted loop at a time. End every list with END.

A list may contain up to 8,191 pairs and 256 descriptors. STATUS bits 3–0 report idle (0), accepted (1), running (2), done (9), cancelled (10) or failed (11). Bits 10–8 distinguish invalid instruction or target (1) from a bus fault (3). Event bits 16, 17 and 18 indicate done, error and cancellation. Write ones to ACK to clear selected events. A new launch clears them all.

### Fixed endpoints (PP capability bit 3)

When F005C370 bit 3 is set, both banks additionally accept COPY operand
bit 8 to hold the source and bit 9 to hold the destination. All other operand
bits must be zero. Apply these flags after exchanging bases. The descriptor
and list fetches still increment. Only a completed payload write advances
progress. The existing stall, stop, fault, reset and event rules apply.
No port changes. Each dispatcher samples the two flags on successful operand
completion and masks the payload offset before the shared address adder.

For the destructive PP download register, wait for AVAILABLE to cover the
whole burst (1–16 words). A premature pop remains a bus refusal. Keep the
job and RAM destination owned until completion or cancellation. Software
targeting earlier hardware must use operand zero.

## Sound

Build 51 implements the sound interface below. The [programmable synthesizer](synth-dsp-v1.md)
is specified for the next MiSTer audio revision. Check its boot signature before accessing DSP registers.

Use [cons32_compact.h](../../compiler/runtime/include/cons32_compact.h) for the sound and list registers. The sample store holds 4 MiB. Byte offsets span `000000–3FFFFF`. The last aligned word starts at `3FFFFC` and advances the cursor to zero. The current and queued voice pointers count sample points up to `3FFFFF` for 8-bit PCM or `1FFFFF` for 16-bit PCM. Set the aligned byte cursor at `F005B000`, then transfer 32-bit words at `F005B004`. Each completed transfer advances once. The mixer scans twelve PCM voices and eight oscillators at 44.1 kHz. The synth window starts at `F005B400`. Sample events use IRQ 5.

Voice n starts at `F005B100 + 0x40*n` for n from 0 to 11. Pointers count signed samples. Divide an aligned byte address by two for 16-bit samples. The last valid point is `3FFFFF` for 8-bit or `1FFFFF` for 16-bit. Stop before changing the active pointers.

| Offset | Operation |
|---|---|
| 00, 04, 08 | Loop START, inclusive END and absolute CURRENT. An initial lead-in may precede START. |
| 0C | Reserved |
| 10, 14, 18 | 16.16 rate up to 8 points per output, volume and pan 0–255 |
| 1C | Bits 0–6 select play, 16-bit, IRQ, filter, interpolation, ping-pong and loop. A loop needs at least eight points. |
| 20 | Read current point |
| 24, 28, 2C | Volume ramp parameters, control and fractional phase with reverse in bit 16 |
| 30, 34, 38, 3C | Next START, END, CURRENT and swap control. Set the three pointers before arming. |

RAMP contains four bytes from least to most significant. They set the lower volume, upper volume, step and divider. Enable requires lower < upper and a nonzero step. Ramp control bits 0–4 enable the ramp, select downward travel, repeat, reverse at a repeated limit and request an interrupt. The volume starts at the opposite limit and advances every divider + 1 output ticks. Writing volume or ramp parameters stops the ramp. Write ones to acknowledge the corresponding voice bits in END status at `F005B00C` and ramp status at `F005B01C`.

SWAP selects disarm (0), once (1), loop (2) or silence (3) at the next boundary. Disarm before editing a queued replacement. A replacement uses the active width. For a loop, NEXT_CURRENT must be at or before NEXT_START.

PLAY clears fraction and direction, STOP retains the point. A control write cancels a pending swap. Direct users of length-based voice registers and timed sample streaming must port their code. [LIBSND](../abi/libsnd-v1.md#compact-mister-board) translates sample ranges, retains its eight-channel allocation policy and schedules tracker events on the CPU. Direct MMIO users may claim the sound device and use all twelve channels.
