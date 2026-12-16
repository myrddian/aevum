<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CSC 1 · physical decode and endpoint behaviour

Companion to [the link contract](csc-io.md) and [the Option B slot encoding](csc-shared-bus.md). Hex values are byte addresses. Ranges include both ends. Register addresses denote aligned words. No register is allocated for the future MMU here. The CPU enforces privilege upstream. Use this exact compact profile in preference to extrapolating from the larger emulator map.

## Decode once

Keep all 32 address bits through master arbitration, request storage, physical snoops, faults and waits. The CPU also keeps the original unaligned virtual byte address for translation faults. Only a positively matched device may use a local word number. Unmatched addresses, holes, zero lanes, misaligned bus words, command 3, unauthorized ROM writes and list references to list registers fault without issuing a device request. Command 0 is idle. Match before narrowing. The word address of a CPU byte access is aligned upstream. Lane i addresses byte A+i, data bits 8i+7 down to 8i, little endian. wdata outside enabled lanes is ignored.

- Success has fault=0 and reason=0. A hard error has fault=1 and reason=0. Soft refusal has fault=0 and nonzero reason. Preserve 1 direction, 2 width, 3 value, 4 busy, 5 full, 6 locked, 7 sealed and all other endpoint codes verbatim. A refused read returns FF in enabled bytes and zero elsewhere. Successful RAM, text, disk-sector and graphics memory reads clear disabled bytes. Return zero on writes and hard errors. No device mutation on refusal. Valid local registers require F lanes unless specified. Check invalid addresses before width, then direction/value, then dynamic restrictions. Preserve the exceptions below.
- All four devices see the same registered payload. Only the decoded slot receives a select. Decode the selected two-bit slot status into the CPU response above. Unselected devices cannot act. Fixed values, holes, invalid local access and retired windows complete in CSC. Devices own dynamic state. Endpoint-local tests on data, status, locks and FIFOs remain local. A busy refusal completes a beat. A wait leaves it pending with no repeated side effects.

## Map and traces

GFX, SND, DISK and SYS are slots 0, 1, 2 and 3. The local fields below are derived from mmio_addr inside the selected slot. They are not extra pins. SYS receives the zero-extended A[15:2] word selector, reconstructs the low byte offset by appending 00, and routes only the specified registers.

| Physical bytes or aligned offsets | Link and local field | Operation at the local terminal edge |
|---|---|---|
| 00000000–00FFFFFF | MEM addr=A | Physical 16 MiB RAM. Cached reads, write through once, any nonzero lanes. |
| FFFE0000–FFFFFFFF | MEM addr=A | 128 KiB ROM. Guest reads only. Only BOOT can authorize upload. |
| F0051000 + 0,4,8 | SYS / INPUT regno=A[3:2] | Read count, front and pop once, or dropped count. Zero-extend. Writes refuse 1. FIFO owns empty behaviour and simultaneous push. |
| F0052000 and F0052010 + 0,4,8 | SYS / TIMER unit=A[4], regno=A[3:2] | Period RW, remaining RO, pending read or acknowledge on write. A write loads period. An expiry wins over a simultaneous clear. Count one legacy timer unit per two advancing C edges. A pending timer write or ACK waits for the next enabled timer edge and commits once. |
| F0054000–F00541FF | DISK word=A[9:2], 0–127 | Read/write currently published sector, any nonzero lanes. Busy gives reason 4. Unseen words read as zero and first partial writes zero the unselected bytes. |
| F0054200 + 0,4,8,C | DISK word=128–131 | LBA RW, status RO, command WO, capacity RO. Write command 0 clears, 1 reads, 2 writes. Invalid command refuses 3. Busy blocks writes. A valid command launches work, host completion raises IRQ3 independently. |
| F0056000 + 0,4,8 | SYS / CON regno=A[3:2] | Mode low 2, cursor low 16, style low 16, RW. Ignore upper write bits, zero-extend reads. Mode selects the board text path. |
| F0057000–F00582BF | SYS / TEXT word=(A−F0057000) / 4 | 1,200 words. Any nonzero lanes. One successful write updates readable text RAM and forwards identical enables to the boot-video mirror. Only character lanes 0 and 2 reach the mirror. Empty text bytes default to 20 for characters and 07 for attributes, including first partial writes. |
| F005A000 + 0,4,8 | SYS / IRQ regno=A[3:2] | Pending RO, enables RW, ACK WO. 11 significant bits. Guest writes ones to clear pending. |
| F005B000–F005BFFF | SND word=A[11:2] | Sound instance owns PCM, ramp probe, legacy synth and program registers. Hold through setup and commit once. Details below. |
| F005D000 | CSC constant | RO returns 01000000 bytes. |
| F005E018 | CSC constant | RO returns 00000008 for compact V2. |
| F005E100 and F005E180 | SEQ0 and SEQ1 regno=A[6:2] | Two 80 hex byte banks. Only register numbers (decimal) 0–3, 9, 10, 12–16. See below. |
| V2 windows below | GFX bank and word | Palette, controls, Copper, edit list and upload. No CPU aperture onto private VRAM. |

### Sound, interrupt and lists

Sound decode uses offset A[11:0]. PCM covers 000–01C and 100–3FC except word 3 within each 40 hex byte voice. Offset 01C is shared with the ramp probe. Legacy synth occupies words 0–9 in each 40 hex byte block at 400–5FF. DSP controls span 600–62C. Aligned full-width accesses to other sound offsets fault. As in [the machine](compact/cons32_machine.sv), a narrow nonzero access to the sound page refuses 2 before a local hole is probed. PCM register, DSP program, probe, synthesis and mixing state stay inside [sound](../sound/compact/cons32_audio_endpoint.sv). A sample-memory transaction uses PCM independently of guest completion. A register request held across a sample tick commits only once on its permitted edge.

SYS owns the interrupt controller. CSC supplies sys_aux_events[5:0] in ascending bit order 0 through 5 for disk IRQ3, sound IRQ5, graphics IRQ6, the combined list IRQ8, graphics IRQ9 and graphics IRQ10. The other active sources stay local to SYS. IRQ events in bit order 0 to 10 are timer 0, timer 1, FIFO nonempty level, disk, tied low, sound, graphics refresh, tied low, OR of both list events, graphics start and graphics publish. Register or qualify all event pulses for one C cycle before the SYS pending update. FIFO uses its post-pop level. Keep pending and enables in SYS at C. OR the two same-clock list events into IRQ8, with no toggle or echo crossing. Deliver the event independent of bus occupancy. On an IRQ ACK edge, a simultaneous new event wins. Sample the post-update enabled IRQ level in CSC on the same C edge as the slot reply, so the CPU consumes the new level with its completion. Maintain IRQ sampling every C edge during stalls and sleep.

List register reads and writes pulse for one C edge, exclusive of completion. Registers 0–3 configure the list and descriptor tables. 9 is WO start/stop, 10 state/error, 12 events, 13 WO event clear, 14 PC, 15 progress, 16 fault address. Preserve [the sequencer's](../io/compact/cons32_compact_seq.sv) busy, command and direction checks. List register reads that receive reason 1 return all ones. A list offers its generated physical address, full-word lanes and held payload. Each source read supplies the next COPY write. MOVE uses the normal global decode. No alternate audio, video or disk control pins.

### Graphics

Match [the compact decoder](../graphic/compact/vr_control.sv) precisely. No claim/probe feedback to the CPU. Bank and word describe the following resolved targets. All unlisted bank/word pairs are illegal. Graphics consumes local tuples only. A legacy wrapper may reconstruct canonical addresses internally until migrated. No local decoder can claim a second global window.

| Bank | Physical window | Local word |
|---|---|---|
| 0 | F0050000–F00503FF palette | A[9:2] |
| 1 | F005C000 plus control offsets below | offset / 4 |
| 2 | F005C010 display | 0 |
| 3 | F0258000–F025BFFF Copper memory | (A−F0258000) / 4 |
| 4 | F005C09C and F005C0A0 Copper controls | 0 and 1 |
| 5 | F0260000–F0264FFF edit memory | (A−F0260000) / 4, 0–5119. Device maps words below 4096 to 1024+word, others to word−4096. |
| 6 | F0270000–F027FFFF FIFO | 0 for every alias. One write per accepted word. |
| 7 | Reserved | Never issue. |

Control offsets in hex are 008, 0B0, 300, 304, 308, 30C, 310, 314, 318, 31C, 320, 324, 328, 32C, 330, 334, 33C, 340, 344, 348, 34C, 350, 354, 360, 364, 368, 36C. In particular 338 is a hole. Memory banks 0, 3 and 5 accept lane masks 1, 2, 4, 8, 3, C, F. Other legal addresses require F. Invalid nonzero widths refuse 2. Graphics owns register permissions, bad-value handling, frozen edits, Copper locks, FIFO space, upload state and graphics diagnostics. Wait for actual acceptance, not just decoding. A valid submission can report later failure in device status.

Retired ranges are handled locally by CSC. Return reason 6 for F005E800–F005ED1F. Return reason 1 for F0059000–F0059FFF, F005C080–F005C08F, F005C0F0–F005C0F7, F005C200–F005C2FB, F0252000–F02523FF, F0254000–F0257FFF, F02A0000–F02ABFFF and F02B0000–F02B7FFF. Retired reason precedes nonzero width checks. Never route retired addresses to RAM.
