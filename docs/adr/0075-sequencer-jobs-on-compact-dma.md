<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0075. Kernel sequencer jobs on the compact DMA banks

**Status:** Proposed. Would amend the DMA section of [compact MiSTer v2](../../spec/devices/mister-compact-v2.md#dma).

## Context

The compact MiSTer machine has two DMA list banks at `F005E100` and `F005E180`. They sit in the
CSC at the memory controller, and since build 74 a RAM COPY moves aligned four-word lines, so a
list moves data faster than any CPU copy loop. They run the v12 command pairs and four-word COPY
descriptors ([ADR 0043](0043-copy-only-fpga.md)): END, MOVE, COPY, SIGNAL, LOOP and JUMP, with
fixed source and destination flags where the PP reports capability bit 3.

The kernel's sequencer jobs (`SeqOpen`, `SeqData`, `SeqWait` and the rest,
[ADR 0032](0032-sequencer.md), [kernel v6](../../spec/abi/kernel-v6.md)) are switched off on this machine:
`seq_available()` is false whenever `machine_compact` is set, and the compact device
specification says the job protocol is unavailable. The protocol relies on registers that only
the four-channel engine of the full machine has:

| Needed by the kernel | Full machine | Compact banks |
| --- | --- | --- |
| Channels | 4 | 2 |
| GENERATION, proving a handle current | Register | None |
| AUTHORITY, DATA and SCRATCH bounds, checked per beat | Hardware | None: a list reaches any address |
| STREAM ring, PUBLISH, timed WAIT, system copy | Yes | None |
| A global pending register for IRQ 8 | Yes | None |
| LIST, COUNT, DESC, CONTROL, STATUS, EVENTS, ACK, PC, PROGRESS, fault address | Yes | Yes, at the same offsets |

So on the MiSTer a program either programs a bank itself, which `libg2` download does, or falls
back to CPU copies, which the sound and graphics sequencer paths do. Most software was written
before the compact banks settled and was never ported to them, so current use does not measure
what they can do. Protected programs ([ADR 0069](0069-resumable-protected-entry.md)) cannot be
given a bank at all, since a list writes any physical address.

The hardware is settled, and [ADR 0070](0070-graphics-checks-in-software.md) already moves
checks the device does not need into software. The missing pieces of the job protocol are
bookkeeping and checks that software can do once per job.

## Decision

Run kernel sequencer jobs on the compact banks, with the kernel supplying in software what the
compact hardware leaves out. No RTL changes.

### One register seam

All kernel access to a channel goes through `seq_bank_read(channel, register)` and
`seq_bank_write(channel, register, value)`. On the full machine they are the current MMIO
accesses. On the compact machine they reach the hardware for the registers it has and a kernel
shadow for the rest:

| Register | Compact backend |
| --- | --- |
| LIST, COUNT, DESC, DESC_COUNT, STATUS, EVENTS, ACK, PC, PROGRESS, ERROR_ADDRESS | The bank |
| CONTROL START and STOP | The bank, after admission for START |
| GENERATION | A kernel counter per channel, advanced by every START |
| AUTHORITY, DATA_BASE, DATA_BYTES, SCRATCH_BASE, SCRATCH_BYTES | Kept in the job, checked by admission |
| HEAD, TAIL, CAPACITY | Read zero |
| FINISH, START_SYSTEM_COPY | Refused |

Jobs 0 and 1 use the two banks. Jobs 2 and 3 are never available on the compact machine.

### Admission replaces hardware authority

The kernel already copies a job's list and descriptors into its own memory, where the program
cannot change them, and rebases every descriptor's RAM address into the job's DATA allocation.
On the compact machine `SeqOpen` also checks every pair once, before the first START:

- The opcode is END, MOVE, COPY, SIGNAL, LOOP or JUMP. A LOOP or JUMP target lies inside the
  list. The last pair is END.
- A MOVE target, `F0000000 | argument`, is one of the authority's MOVE targets below.
- A COPY descriptor has a word count of 1 to 524,287, aligned addresses, direction 0 or 1 and
  operand flags only where capability bit 3 allows them. Its RAM span lies wholly inside DATA,
  and its other span is one of the authority's COPY endpoints below, as a fixed address where
  the list says so. A job's descriptors are COPY descriptors whatever its authority: there is no
  STREAM descriptor on the compact banks.

A SOUND job may:

- MOVE to the registers of each synth voice in its voice mask, `F005B400 + 40h × voice`
  offsets 00–1C, as on the full machine;
- MOVE to the registers of any of the twelve PCM voices, `F005B100 + 40h × voice` offsets
  00–3C but the reserved 0C and the read-only 20, since the sound claim behind SOUND authority
  is exclusive;
- MOVE to the sample cursor `F005B000`, and COPY to the sample data port `F005B004` as a fixed
  destination.

A GRAPHICS job may:

- MOVE to Copper select `F005C09C`, COMMIT `F005C30C`, the PP job registers
  `F005C374`–`F005C384` and the upload registers `F005C340`–`F005C344`;
- MOVE to the upload CONTROL `F005C348`;
- COPY within the Copper banks `F0258000–F025BFFF`, the frame slots `F0260000–F0263FFF`, the
  frame list `F0264000–F0264FFF` and the upload window `F0270000–F027FFFF`, and from the PP job
  data port `F005C38C` as a fixed source.

Both Copper banks are admitted: a write to the shown bank can only spoil the owner's own
picture.

Every RAM extent of a job is then in memory the kernel owns and pins, and every other address
it touches is on these lists, so a job reaches no kernel memory, no other program, no interrupt,
disk, input or MMU control and neither bank. The lists are the specification's to extend.
Adding an endpoint needs a test, not a new ADR.

A job that passes admission runs at the engine's full speed. Admission costs one pass over at
most 8,191 pairs and 256 descriptors at open, not per transfer.

### Events

IRQ 8 has no pending register on the compact machine. `seq_interrupt` reads the EVENTS of each
bank that holds a kernel job, records and acknowledges them and wakes waiters, as the full
machine's handler does from its pending register. It leaves the EVENTS of a bank that holds no
kernel job alone.

### The kernel owns both banks

Decided by the owner on 2026-12-20: no program programs a bank itself, privileged or not. Every
DMA transfer on the compact machine is a kernel job. `libg2` download, the one program that
programs a bank today, becomes the graphics driver's `DOWNLOAD` request of
[ADR 0076](0076-driver-requests.md). It was first built as a job whose COPY moves the PP job data
into DATA, but the PP's data FIFO holds only a few words, so a job a burst spent its time in setup:
a 64 KiB download took 29.4M edges, against 3.6M when the program drove the bank. The kernel now
pops the port itself in one request a download, which took 1.6M. Code that read
bank registers directly to follow a job, such as the GENERATION and PC reads of the `libgfx`
queue, uses `SeqStatus`.

### Streams without STREAM

Sound streams need no STREAM command on the compact machine. A ring lives in DATA, a COPY moves
each filled part through the sample data port to the sample store, and MOVEs of a voice's NEXT
pointers and swap control queue it, as the voice registers already allow. The sound libraries
adopt this when they are ported.

## Consequences

- The fastest transfer path on the MiSTer becomes available to every program through one API,
  the same on both machines, and to protected programs through the system call wrappers, with
  no DMA trap driver. The kernel stays the only owner of physical DMA addresses, as ADR 0069
  requires.
- A program that wants no extra copy keeps its working buffer in the job's DATA, which
  `SeqData` returns, as sound rings already do. A transfer into any other buffer costs a CPU copy
  out of DATA.
- A new kernel ABI version makes the sequencer calls available on the compact machine, and the
  compact specification's DMA section changes from "unavailable" to this backend.
- Two channels instead of four: at most two jobs run at once.

## Migration

1. The register seam on both machines, with no change in behavior on the full machine.
2. The compact backend: shadow registers, the two channels, admission and the interrupt.
3. Run the existing sequencer tests on the compact C model, then the RTL bench.
4. Move `libg2` download onto a job.
5. A bandwidth bench: a job COPY RAM to RAM and RAM to the upload port against the same list
   programmed directly and against MOVEW.
6. Port the `libgfx` queue and the sound sequencer paths, and wrap the calls for protected
   programs.

## Open questions

1. Are the endpoint lists complete for the graphics and sound work the owner expects, such as
   VRAM uploads, downloads and sample streaming?
2. How does a program run a checked list again? Without WAIT a compact list cannot hold until the
   program has filled DATA, and `SeqOpen` starts a list at once. `SeqPrepareGraphics` and
   `SeqStartGraphics` start a graphics list on request, once. Repeated transfers, such as sample
   streaming or per-frame uploads, want a `SeqRestart(handle)` that starts a finished job's list
   again on its channel, with a new generation and no second admission.
