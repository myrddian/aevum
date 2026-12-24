<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# ÆVUM kernel ABI v17 · Stack faults repaired and trapped devices (ADR 0073, ADR 0069)

[Kernel v16](kernel-v16.md) ends a protected task at its first fault. With the restartable
instructions of [ADR 0073](../../archive/adr/0073-user-mode-default-and-restartable-instructions.md),
every user instruction can be retried at PC once its page is mapped, so v17 repairs one kind of
fault: the first touch of a stack page. It also gives protected programs their first device,
the sound page, through a virtual device driver ([trapped devices](#trapped-devices)), and
keyboard and pointer [input](#input). It adds no export, no error and no frame word, and
changes nothing outside protected programs.
Everything in v16 not named here stands.

## Stacks

At start only the top page of each stack is mapped: `00383000` for the data stack and `003C3000`
for the return stack, which holds the `TaskExit` return. The ranges and guard holes of the
[v16 layout](kernel-v16.md#programs) are unchanged.

A load or store to an absent page inside either range, MMU status `82` or `8A`, is repaired: the
kernel takes a page for the task, clears it, maps it read and write, and resumes the frame at PC.
The instruction runs again from its start, or from the progress it committed (ADR 0073 rule 3).
A page once mapped stays until the task ends, which frees it with the task's other pages. The
repair runs as the task, on its own stack slot with interrupts enabled, like any other exit that
is not a fast system call.

Every other fault still ends the task with -1 and a `TRAP task` line: an instruction fetch, a
denied access, an absent page outside the stacks, a stack overflow or underflow past the range,
which the stack bounds check reports, and a repair that finds no free page.

## Trapped devices

No device page is mapped for a protected program, as in v16, so a device access leaves user
mode as an absent load or store, MMU status `82` or `8A`. Before the stack repair, the kernel
offers that exit to the driver owning the fault address, in the style of the trap-and-emulate
drivers of [ADR 0069](../../archive/adr/0069-resumable-protected-entry.md#trapped-devices). The
kernel reads the instruction at the frame PC through the process's tables. When it is `LOAD`
with the address on top of the operands, or `STORE` with the address on top and the value
below, and the driver allows the access, the driver performs it once on the real register.
The kernel then leaves the loaded word in place of the address, or drops both store operands,
and resumes the frame at NPC. A protected program therefore writes device code exactly as a
privileged one does, and a trapped access never reaches the bus.

| Driver | Addresses | Allows a word access when |
| --- | --- | --- |
| Sound | `F005B000`–`F005BFFF`: PCM, synth, filter, DSP | The task holds the sound claim |
| Graphics | `F0050000`–`F0050FFF` palette, `F005C000`–`F005CFFF` registers, `F0258000`–`F025BFFF` Copper, `F0260000`–`F0264FFF` slots and list, `F0270000`–`F027FFFF` upload window (stores only), `F02A0000`–`F02ABFFF` glyph map | Always; see [Graphics](#graphics) |
| System | `F005A004` IRQ_ENABLE and `F005E018` SYSTEM_FEATURES | Loads only |

The sound claim is the one `SoundAcquire` takes for any task, so v17 adds export 31,
`SoundAcquire`, to the [services](kernel-v16.md#services), with no argument. The claim is
released when the task ends. An access no driver
owns, an access without the claim, a register's refusal and an address in a driver's range where
the device has no register (a bus error) all end the task with -1 and a `TRAP task` line, as any
unrepaired fault does. One refusal does not: a V1 scene
[SUBMIT](../devices/mmio-v4.md#video-registers) (`F005C004`) that finds the renderer or the Blitter busy, which
another task can make so at any time. That store is dropped and the task reads the refusal from STATUS and
PUBLISHED. No such access stops the machine or another task. Each emulated access costs a full user exit
and service, so a driver suits register traffic, not sample streams; a later release can add
a staging buffer and a doorbell for those.

## Input

Keyboard and pointer input stay with the kernel, which drains the input FIFO and routes each
event to the foreground task of its console, so the FIFO gets no driver. v17 adds three
[services](kernel-v16.md#services), each as for any task:

| Export | Call | Note |
| --- | --- | --- |
| 26 | `GetChar` | Blocks until a character |
| 37 | `GetEvent` | Blocks until a key, character or, once opted in, pointer event |
| 63 | `ConPointer` | Opts a console in to pointer events; -1 for another task's console |

## Files

Protected programs may call the file system exports below, with the results of v16. A path is
copied in and must fit 256 bytes with its NUL, or the call returns -4. A data buffer is staged in
kernel pages for the call: a write's bytes are all copied in before the file system sees them, so
a write commits all of them or none, and a read's are copied out after it. `FileRead` and
`FileReadAt` return the file's size, as for any task, and only the bytes they filled are copied
out. `DirList`'s whole buffer is copied in and back, so bytes it does not fill keep their values. A
buffer the page pool cannot stage returns -3, and a buffer that is not user memory with the access
needed returns -14 before the file system is entered.

`FileRead`, `FileReadAt`, `FileWrite`, `FileAppend`, `FileDelete`, `FileStat`, `FileRename`,
`DirMake`, `DirList` and `DirChange` are served; `FileSize` was already.

## Pointers

A system call's pointer into an untouched stack page maps that page as the access would, before
the range is checked, so a program may pass a local variable it has not yet written. A process has one thread. Sequencer DATA views can be
revoked while a service blocks, so each copy translates again under the kernel lock in
pieces of at most 128 bytes. Pointers anywhere else are checked exactly as in v16.

## Graphics

Following [ADR 0076](../../archive/adr/0076-driver-requests.md), a protected program uses Graphics
V2 through the graphics libraries through its device registers and requests.

- **Calls.** `GraphicsAcquire`, `GraphicsOwned`, `GraphicsEpoch`, `GraphicsRestores`,
  `GraphicsWait`, `WaitFrame` and `SceneLessee` are served as for a privileged task.
  `GraphicsCommit` and `GraphicsUploadOpen` return -13 unless the task holds the graphics claim.
  `SymLookup` returns the stub address of a served export, which equals its shim address, and 0
  for any other name.
- **Trapped pages.** For the claim owner the graphics driver performs an access as the
  sound driver does. Without the claim a store is dropped and a load reads 0, so a program that
  loses the screen runs on and finds the loss at its next call, as it finds a device LOST. A store
  to `COMMIT`, `UPLOAD_DEST`, `UPLOAD_LENGTH`, `UPLOAD_CONTROL` other than ABORT (2), or a
  `GFX_CONTROL` value with a bit other than STOP, ONCE and LOST_ACK ends the task, with or
  without the claim.
- **Requests.** Export 129 is `I32 DriverRequest(U32 driver, U32 op, U32 a, U32 b, U32 c)`.
  An unknown driver or operation returns -12. Driver 1 is graphics, whose operations need the
  claim except PROBE, or return -13:

| Op | Name | Effect |
| --- | --- | --- |
| 0 | `PROBE` | Returns 1 for a protected caller and 0 for a privileged one |
| 1 | `UPLOAD(src, words)` | With an upload open, pushes `words` words from `src` into the upload window, a page at a time, and returns the count. -4 with no upload open, -14 for a bad `src`, -5 if the window refuses a push, which aborts the upload |
| 2 | `RESULT(out)` | Writes `COMMIT_RESULT` and `COMMIT_SEQ`, read with interrupts off, to `out[0]` and `out[1]`. Returns 0, or -14 |
| 3 | `DOWNLOAD(out, words)` | Pops up to `words` (1 to 16,384) words of PP job data into word-aligned `out` as the PP makes them available, and returns how many: fewer once none has arrived for 256 reads, -6 when none did. The kernel reads the port itself; no program drives a DMA bank ([ADR 0075](../../archive/adr/0075-sequencer-jobs-on-compact-dma.md)) |

- **Blocks.** A `MOVEW`, `MOVEB`, `FILLW`, `FILLB` or `OUTW` that faults on a page a driver owns is finished in the same
  exit: the kernel performs its remaining units in order, forwards or backwards as the CPU would,
  each device word through its driver and each RAM word through the process's tables, and
  replaces the three operands with 0. More than 4,096 units are done 4,096 at an exit, the rest
  left in the operands for the retry at PC. A unit the driver refuses ends the task. For `OUTW` only the RAM source
  advances. An `OUTW` of aligned words to the sound sample, DSP image or DSP parameter port goes to the device in
  bursts of up to 32 words, with the sound claim checked for each burst.
  `MOVER`, `FILLR` and `MOVEK` use the eight-word user descriptor. They checkpoint
  addresses and row and column progress between chunks. The final chunk returns zero without
  writing the descriptor. A refused unit ends the task and earlier writes stand.
- **Narrow accesses.** A byte or aligned halfword load selects and extends its lane of a
  driver read. Partial stores merge lanes under the lock only in the palette, Copper, slot,
  list and glyph storage windows and sound controls `F005B010` and `F005B014`. The driver
  never reads a command or a FIFO to construct a partial write.
- **Instructions.** A privilege trap at `DI` or `EI` resumes after the instruction with nothing
  changed; user interrupts stay enabled. `RDCTX 7` pushes the user's IE, 1, and `RDCTX 2` and
  `RDCTX 3` push the data stack's limit and base, in either the short or the long form. Any other
  privileged instruction, and `RDCTX` of another selector, ends the task.

## Sequencer jobs

[ADR 0075](../../archive/adr/0075-sequencer-jobs-on-compact-dma.md) keeps the physical DMA
banks in the kernel. A direct START store terminates the caller. The doorbell is a checked
job submission. `SeqOpen` and `SeqPrepareGraphics` copy the configuration, list and descriptors
from the caller, including the immutable payload for a prepared job. The kernel validates the
copies and translates checked DATA offsets to physical addresses before starting the bank.
A job cannot use MOVE to bypass the protected commit and upload rules.

`SeqData` maps only the job's private, page-aligned, zero-padded data allocation, up to
1 MiB, at `00800000` plus 1 MiB per bank. No list or descriptor is user writable after
admission. Closing or revoking the job unmaps the allocation before reuse and invalidates
cached translations on reentry. `SeqStatus`, `SeqStopStatus` and `SeqWait` copy status back
with the physical error address cleared. `SeqStartGraphics`, `SeqPublish`, `SeqFinish` and
`SeqClose` use the same ownership and claim checks as other tasks.

## Private pair heaps

Each protected process starts with one zeroed page at `00320000`, readable and writable
only through its own mappings. Its first CONS returns `00320001`. The cursor advances by
eight bytes up to the exclusive limit `00321000`. The native full-heap trap still applies.
The page belongs to the task and is reclaimed with its stack run. PAIRSET stays privileged.

The kernel records the virtual cursor before a user exit restarts the task on supervisor
stacks. On user entry it reinstalls the process's own bounds and cursor with PAIRSET.
A fast syscall that resumes directly keeps the live tuple. Neither path changes the trap frame.

Two copies of the protected guest allocate pairs at identical virtual addresses, yield
between allocations and check the cars, previous links and progress of their own cursors.

## Tests

The [protected test program](../../tests/kernel/protected/ptest.c) adds a check before its copy
checks: 8 KiB of locals spanning the lower pages of the return stack, which a system call writes
into first and then `FILLW` and `MOVEW` cross, each faulting part way. The words must all hold the
fill, and the [test kernel](../../tests/kernel/protected/main.c) requires at least two repairs.
A [device mode](../../tests/kernel/protected/ptest.h) reads the sound status without the claim
and must end with -1. The full program then takes the claim, writes the filter resonance,
reads it back and clears it, and the test kernel requires exactly three emulated accesses
and two terminated tasks. The test kernel gives the full program the system console with
`TaskForeground` and pushes a character event, which the program must read with `GetEvent`
before opting the console in and out of pointer events. Any task may opt in the system
console, and a register's own refusal still ends a sound access. The program also writes,
appends, reads back whole and at an offset, stats, lists, renames and deletes a file of its own,
each buffer across a page boundary, checks that a read at an offset fills no more than it asked
for, and that a read into unmapped memory returns -14. Last, it executes `DI`, `RDCTX 7`, `EI`,
`RDCTX 2` and `RDCTX 3`, which the test kernel counts as five emulated instructions, and probes
the graphics driver. On a Graphics V2 machine it then takes the graphics claim, writes and reads
back a slot word, fills and moves eight slot words with `FILLW` and `MOVEW`, uploads 64 words
through `UPLOAD` and 64 more with a `MOVEW` into the window, waiting for each to drain, and reads
the commit pair through `RESULT`. A commit mode stores to `COMMIT` and must end with -1, so the
test kernel requires four terminated tasks including the raw bank store. The
[transfer guest](../../tests/kernel/protected/ptest_transfers.c) exercises narrow operations,
byte blocks, rectangles, `OUTW`, checked job submission and DATA revocation. The same `make test-mmu-kernel-model` and
`sh fpga/test/compact/test.sh --mmu` runs cover it; the model's script requires the graphics
checks on its Graphics V2 run.

## Not in this release

Demand paging of the image, the heap and memory-mapped files; growing a stack past its range;
reclaiming stack pages before the task ends; and the remaining items of v16.
