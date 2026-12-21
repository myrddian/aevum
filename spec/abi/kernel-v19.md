<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v19 · Protected launch and threads

Proposed extension of [v18](kernel-v18.md) and [ADR 0077](../../archive/adr/0077-protected-threads.md).
Existing service numbers and the hardware trap frame stay unchanged.

## Launch

The default kernel installs the protected loader before starting its session. Shell commands,
pipeline stages and tasks launched by path enter new protected address spaces. Each has its own
ELF backing, globals, arguments, libc state, reservation table and initial thread.
`TaskRun` and `TaskRunWith` accept `TASK_RUN_PRIVILEGED` (bit 8 of priority) from supervisor
callers. User launch services allow interactive and background priorities only. The flag
cannot be inherited by a command or supplied through a packed argument list.

The emulator selects the MMU handlers for a kernel carrying the 16-byte payload suffix
`CONS32:MMU:USER1`. FPGA loader images need MMU microcode separately. This suffix is an
image selection hint. Privilege enforcement happens in the kernel.

## Threads

`TaskSpawnFn(fn, name, priority, heap_pages)` starts a no-argument function in the caller's
program. A return exits with zero. An explicit `TaskExit` returns its code to `TaskWait`.
An invalid priority, null name or address outside the program's executable text returns
-4. An inaccessible name returns -14. The final argument is a legacy size hint. The
program already owns its heap, and a thread cannot resize its initial reservation.

All threads share the image, argument storage and heap reservations. Only the leader
receives arguments from TaskArgv. A sibling starts with zero arguments. Each task has its
own stacks, trap recovery record, pair page and allocation cursor. Stack bounds are the
same in every thread. Pass data through a global or heap allocation. An address on the
caller's stack names a different object in the receiving task. A DMA or console view
must be obtained by the task using it.

The first word of the private read-only, non-executable page at `0x00310000`
contains the task ID for local library checks. A sibling reads its own ID at
the same address. The kernel derives caller identity from the scheduler on
every device request. It never takes identity from user memory.

`ProgramLock` is recursive to 16 levels. Contenders sleep while the holder can run.
An unbalanced unlock or excessive nesting terminates the caller with -4. The lock
releases at exit or trap recovery. The last return from a thread leaves the program
alive. Ending the leader cancels all its threads and returns all shared pages.
`TaskInfo` hides kernel entry addresses and reports all virtual heap pages reserved
by a protected program. `TaskMem` still refuses another task's layout.

## Shell monitor

PEEK and POKE require supervisor mode. SymLookup resolves callable export slots.
SymName accepts an address in a callable slot, writes its byte offset if requested
and returns the name at 0x00310004 in the calling thread's read-only page.
The next successful lookup replaces the name. An unknown address returns null.

## Additional mappings

| Virtual interval, end excluded | Purpose |
| --- | --- |
| `00340000–00380000` | Argument vector and strings |
| `00400000–00800000` | Pair reservations via `PagesTake(n \| PAGES_FOR_PAIRS)` |
| `01000000–30000000` | Large image |
| `30000000–34000000` | Shared memory views |
| `34000000–38000000` | Console pixel views |
| `38000000–40000000` | Reserved for read-only history views |

`PairArenaConfigure` pins the selected low reservation until unbound. PAIRSET retains
its existing upper bound. The general heap still starts at 40000000 hex. The first
fetch from a writable page of a `PagesTakeCode` run seals it executable and read-only.
Ordinary data and stack pages are never executable.

## Device requests and shared views

The [driver request ABI](../../archive/adr/0076-driver-requests.md) keeps its five arguments.
Driver 1 retains operations 0 through 3 and adds the following operations.

| Op | Arguments | Result |
| --- | --- | --- |
| 4 SESSION | task id, epoch, flags | Check task, claim and optionally epoch and routing |
| 5 PATCH | pair array, count, epoch | Write 1 to 16 validated transfer words under the claim |
| 6 ROUTE | flip count, raster plus mode shifted by 8, route plus front shifted by 8 | V1 binding state |
| 7 GLYPH_COLUMN | position, source, epoch | Restore one column on devices with a glyph map |
| 8 GLYPH_PAINT | position, value, epoch | Fill contiguous columns |
| 9 GLYPH_READ | position, destination, epoch | Save one such column |
| 10 DESKTOP_RGB | palette index, 0, 0 | Read one of the first 16 desktop colours without a claim |
| 11 FENCE | stamp, event, 0 | Owner poll for a started (0) or published (1) commit |
| 12 SPRITE | descriptor address, flip count, binding | V1 guarded 16-word sprite write |
| 13 GATES | part, flip bits, scene size | Prepare the next V2 LIBGFX submission in one driver call |
| 14 PUSH | source, descriptor, epoch | Upload a bounded prefix of packed rows |
| 15 POLL | stamp, epoch, flags | Check ownership, epoch and a frame event together |
| 16 TAKE | stamp, epoch, binding | Reuse started owner storage or disarm the scene gate |
| 17 SUBMIT | part and flips, epoch, triplet address | Prepare the gates and issue one commit |
| 18 GLYPH_ROWS | position, descriptor, epoch | Write up to eight resident glyph rows |
| 19 SETTLE | sequence, epoch, binding | Release a pending owner commit |
| 20 RAW | raster flip, epoch, output triplet | Submit a compact raster list once |
| 21 BANK | source, count and offset, epoch | Write one compact working-bank span |

RAW and BANK require the current compact owner with no lessee. Both check the epoch
and a resident aligned single-page buffer under the exit guard. Zero declines before
any write, allowing a guarded retry. BANK packs 1 to 16 words in the high half and
the starting word in the low half. Descriptors occupy words 0 to 4095, the list 4096
to 5119. No span crosses this boundary. One means complete and -1 means a device refusal.
RAW takes a flip bit and writes the sequence returned by the lock tracker to word zero.
One requires the caller to settle that sequence. Two means ONCE was released and
words one and two contain the published and started stamps. Never replay either result.

The initial libc arena must fit the total pool size. The task table reports the initial
reservation even before first touch. Later PagesTake reservations may exceed RAM.

SESSION flag bit 0 checks the epoch. Bit 1 also requires ONCE, the raster in bit 2
and the video mode in bits 8 to 31. Bit 3 returns BUSY if the session is current
and the commit slot is validating or pending. FENCE samples the commit state before the
started stamp. It reports OK, PENDING, CONFLICT for a discarded commit or lost
claim, or INVALID for an inline list error on the requested unpublished stamp.

ROUTE returns 1 for a current binding and 0 on a mismatch. Bit 5 of the third
argument includes the blitter busy check. Bit 4 checks both blitter and scene
renderer and reports -1 if the scene is leased. Either option returns 2 if
the binding is current but the requested engines are busy.

SPRITE uses ROUTE with both engines checked. The binding holds route in bits 0 to 1,
front in bit 8, sprite index in bits 9 to 15, raster in bit 16 and mode in bits 24 to 31.
Reserved bits are ignored. The driver checks the complete source and keeps interrupts
masked from the route check through the last word written. Only a return of 1 writes
the slot. The other route results leave it unchanged, including 0 on V2 without a
scene lease. An unreadable source returns KERR_FAULT.

GATES implements the [LIBGFX working set](libgfx-v3-frames.md#the-working-set).
Part 0 selects the owner, 1 the scene and 2 both. A single part takes a boolean flip.
For both parts, bit 0 requests a raster flip and bit 1 a scene flip. The size word
is used only for a scene flip. The caller drains uploads and checks the commit slot
first. A return of 1 leaves STOP and ONCE set and arms the requested parts for the next
commit. The caller still calls GraphicsCommit once and uses its return as the stamp.
A return of 0 changes nothing. This includes a missing V2 claim, a scene lease or
a lease author, an unstarted part and an invalid selector or flip. LIBGFX then uses
its usual individual gate operations, preserving unstarted stamps.

PUSH accepts a four-word descriptor containing VRAM byte address, row width in bytes,
row count and destination stride in bytes. The width is positive, the stride at least
the width and all addresses, widths and strides word aligned. One through four packed
source rows together fit one 1024-byte chunk. The descriptor and source each occupy
a single resident user page. The protected driver validates the whole destination,
claim and epoch before the first OPEN. Every row goes through the ordinary upload lock
tracker. The low byte returns the number of completed rows. Bit 8 reports an aborted
MOVEW. Otherwise the caller can resume at the first unsent row through the ordinary
guarded path, including on zero when the fast path is unavailable.

POLL uses bit 0 for published instead of started. Bit 1 checks the SESSION binding
with raster in bit 2 and mode from bit 8. A stale binding returns CONFLICT and a stale
epoch without the binding check returns LOST. Bit 3 also requires a free commit slot.
A busy slot changes an otherwise successful result to PENDING. Callers take a fresh
snapshot after every wait.

TAKE and SUBMIT are optional protected fast paths. A return of 0 declines before
any write and the caller retries through the ordinary guards. Both require the owner,
a matching epoch, a free commit slot and no scene lease. TAKE checks the SESSION raster
and mode, STARTED and optionally PUBLISHED (bit 1). Bit 0 selects the scene gate.
Without it the owner releases staging slots 17 through 19. Success returns 1.

SUBMIT packs the GATES part in bits 0 and 1 and the flip argument above it. It requires
an idle upload engine and a word-aligned, resident writable triplet within one page.
Word zero supplies the scene size. Success returns 1 with COMMIT_SEQ, PUBLISHED_COMMIT
and FRAME_COMMIT in the triplet. Validation, refusal and publication follow the same
rules as an ordinary commit. Submission alone does not establish success.

GLYPH_ROWS uses the PAINT rectangle encoding and a two-word descriptor with source
address and stride in words (zero repeats the first row). It accepts up to 256 words
in total. A matching owner and epoch and all source translations must be established
before the first write. A decline returns 0, completion 1 and a device refusal REFUSED.

SETTLE checks the same owner, binding and epoch and the exact sequence before
releasing a pending commit with ONCE. It returns 2 during validation, 1 on success
and 0 for ordinary handling, including a refusal or a leased scene.

Each patch pair contains a word offset from slot zero and its value. Only slots 32 through
254 qualify. The driver checks the entire array before touching the device, then verifies
ownership, epoch and absence of a scene lease. Columns pack x, y and row count at bits
0, 8 and 16. PAINT packs width minus one in the top byte. They must fit the 128 by 96
map. Each group of at most eight rows and at most 256 cells rechecks
ownership and epoch. Column operations are unavailable on compact hardware.

Driver 2 operation 0 STEP sets a legacy synth voice's frequency, low eight volume bits
and gate in bit 8 of its third argument. It requires the sound claim and a voice from 0
through 7. It preserves all other control bits. The compact DSP has no such register bank.

Driver 2 operation 1 NOTE takes a voice, a pointer to one SndVoiceSpec and a zero.
The driver stages and validates the complete descriptor, then checks the sound claim
before lowering the gate, setting the voice and raising the gate in one critical section.
LIBSND exposes this operation as snd_voice_trigger. Rests still use snd_voice_gate.

Driver 3 operation 0 STATE takes a sequencer handle and two zeroes. It returns the low
status byte only after matching the caller, the handle and the hardware generation. An
invalid or stale handle returns KERR_INVALID. This poll leaves all job events intact.

Driver 4 operation 0 IDLE_EDGE takes three zeroes. A protected caller with no
pending console input receives the current TimeEdges sample, without consuming
input. Zero or KERR_NO_SERVICE asks the caller to use KeyAvail and read its own
clock if needed. The sample applies only to the current scan of waiters.

A console child publishes pixels through ConSurface(0) and ConDamage. The display owner
uses the corresponding console id, uploads the pixels and presents the result. A mapped
surface grants no graphics doorbells. View mappings are task-local and the kernel revokes
them when their backing storage is released. History views are read-only.

## Verification

The [protected libc program](../../tests/kernel/protected/heap.c) checks shared frames,
stack and pair separation, termination, privilege rejection and program lock cleanup.
The parent measures the page pool across program teardown. Use `make test-mmu-kernel-model`
and `sh fpga/test/compact/test.sh --mmu` for the model and RTL respectively.

The supervisor fixture is a separate test kernel. Use it for probes that must change IRQ
masks, address a physical task or inject a hardware failure. Shell, desktop, demos and
ordinary application tests use the protected kernel.
