<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Synthesis program image and guest ABI v1

**Status — implemented, and extended by [revision 2](../devices/synth-dsp-v2.md).** The [device contract](../devices/synth-dsp-v1.md) and [ISA](../isa/synth-dsp-v1.md)
specify execution. This document defines the required loader and tooling behavior.
[Kernel v13](kernel-v13.md) and [LIBSND](libsnd-v1.md#programmable-synthesis) implement loading
and playback on the compact emulator. [Revision 2](../devices/synth-dsp-v2.md) extends this format.
Build 51 has no DSP. Debugger stepping and resumable DSP snapshots remain future work.

## Image format

A `.DSP` file is exactly 4,128 bytes. Integers and instruction words are little-endian. No native structs,
relocations, pointers, optional sections or padding after the final word. The 32-byte header precedes
a fixed 4,096-byte payload. Offsets are decimal bytes from the start of the file.

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | ASCII `C32D` |
| 4 | 2 | Format version, 1 |
| 6 | 2 | Device ISA major, 1 |
| 8 | 4 | Nonzero PATCH_ID chosen by the patch author for this parameter ABI |
| 12 | 4 | SHAPE as defined in the [ISA](../isa/synth-dsp-v1.md#scheduling) |
| 16 | 4 | Sample rate, 44100 |
| 20 | 4 | Payload words, 1024 |
| 24 | 4 | Reserved, zero |
| 28 | 4 | CRC-32/ISO-HDLC over bytes 0–27 followed by 32–4127, excluding the CRC field |
| 32 | 1,024 | Program, 256 instruction words. Words at and beyond body length L are zero |
| 1,056 | 1,024 | Initial parameters, 256 low-24-bit words, high bytes zero. Unused records are zero |
| 2,080 | 2,048 | Wave table, 512 sign-extended signed 16-bit words |

Use reflected polynomial `EDB88320`, initial and final XOR `FFFFFFFF`.
The check value for ASCII `123456789` is `CBF43926`. A checksum catches corruption, without authenticating
an author. The payload order is also the order of writes to IMAGE. Store the low 24 or 16 bits for
parameters or table entries respectively. Software validates canonical extensions and zero padding.
An empty wave table is encoded as 512 zeros.

PATCH_ID identifies only the logical register layout. It cannot confer privileges or allocate physical MMIO.
An instrument author must document each index, unit, range and initial value. Assign a different ID
when breaking that contract. A caller must check both generation and ID before playing an installed patch.
Use an optional human-readable symbol map outside the binary. A SID-style and a two-operator program may
use the same parameter indices differently. Neither can redefine the sound window or PCM controls.

## Ownership and persistence

The existing [sound claim](../../kernel/sound.c) belongs to one task. The
[LIBSND session](../../system/libsnd/session.c) is task-local. The installed image belongs to the device.
Changing a program requires the ordinary cooperative claim even when PCM is idle. Direct MMIO has the same
cooperative limitations as the present hardware. A foreign task issuing raw stores is outside this ABI.

[Kernel v13](kernel-v13.md) exports `U32 SoundDspVersion()` at profile index 124.
LIBSND uses dynamic lookup. A missing export or zero device ID disables hardware operations.
Offline inspection and the [host tools](../../toolchain/dsp/README.md) still work.

The shell provides the following operations. Mutating operations require the kernel claim.

| Command | Effect |
| --- | --- |
| `DSP LOAD /USER/ENZO/ACID.DSP` | Install and verify metadata, report generation and release the claim |
| `DSP INFO /SYS/SOUND/TONE.DSP` | Validate a file and display its schedule without acquiring sound |
| `DSP INFO` | Report capabilities and installed ID, generation, state and cycle use without altering sound |
| `DSP PLAY` | Acquire sound, select the installed generation, play with defaults and retain ownership until quit |
| `DSP DROP` | Acquire sound, stop, invalidate the image and return to the factory profile on release |

A custom player can supply note data instead of relying on initial parameters. Firmware can be silent
until its first gate event. DSP INFO checks the cached boot capability, then uses read-only status, checks generation before and after reading metadata
and retries if it changed. Only read installed metadata while the image-valid bit is set.

1. `DSP LOAD /USER/ENZO/ACID.DSP` reads and validates the entire file before touching sound. Reject
   truncation, trailing data, unsupported versions, bad fields or checksum, noncanonical padding, illegal
   opcodes, local index errors and excessive cost. The assembler and guest loader independently check
   all L words. A validation failure leaves the prior image and playback unchanged.
2. Acquire sound through SoundAcquire. On contention return busy. Check the kernel's cached [boot capability](../devices/synth-dsp-v1.md#discovery-and-bus-contract).
   Never issue the discovery handshake or probe holes from a user task.
   On unsupported hardware exit cleanly without accessing DSP words. Do not alter an existing owner.
3. Issue STOP, wait for completion, then BEGIN, SHAPE, PATCH_ID, 1,024 IMAGE writes and COMMIT.
   Check every bus reply. Wait for STOPPED, image valid and changed generation. Report the ID and
   generation. Never issue RUN implicitly on LOAD. The loader may now exit. No pointer into its RAM survives.
4. A later player acquires sound, waits for ownership cleanup, verifies ID and generation and requests RUN.
   After PRIMING, every note or control batch uses PARAM followed by APPLY. The submitting task remains
   resident to play. For 33 or more edited words, split across frames. A claim covers the whole sound
   endpoint. The same task may also run the 12 PCM channels.
5. For each asynchronous command record STATUS sequence before issuing, then wait for a different sequence
   and verify the resulting state and fault reason. Allow at least four complete sample intervals after
   acceptance before declaring timeout. A fault or timeout ends playback. Request QUIET, report failure
   and return through normal cleanup. Never spin with interrupts disabled or the kernel lock held.

### Kernel responsibilities

- At owner exit, trap, kill or [graphics HOLD](../../kernel/graphics_group.c), stop PCM and disable the
  shared filter as today. Issue QUIET through the sound bus on a DSP-capable board. QUIET on this profile
  replaces writes to eight legacy voice controls during cleanup. Disable any queued DMA writer owned by
  the departing task before releasing the claim. Do not poll under the scheduler lock.
- Keep a pending-cleanup flag. The next SoundAcquire must return busy until QUIET has completed.
  To support existing direct MMIO clients, automatically request RESTORE after QUIET, outside the lock,
  before granting the next claim. Account for a pending restore the same way. The kernel can advance this
  sequence on subsequent acquire attempts or in a deferred task. A failed cleanup leaves the claim unavailable
  until recovery. A released owner cannot keep synth output running.
- A resumed borrower must regain the claim under the [existing resume rules](../../kernel/graphics_resume.c),
  wait for cleanup, recheck generation and explicitly restart the user program. Reload parameters from
  software. Clear the previous owner's DSP oscillator and effect histories.
  Hardware filter decay still follows the mixer rules.
- On entry to legacy LIBSND select silent FACTORY before [voice register writes](../../system/libsnd/backend.c).
  An owner switching back to user playback must explicitly RUN. LIBSND shutdown requests QUIET in user
  mode and preserves the existing distinction between ending a library session and releasing a kernel claim.
- Code, initial parameter values and the table survive exit, HOLD and RESTORE. They are replaced at BEGIN,
  forgotten at DROP, and invalidated on reset. There is one user slot. A loader killed after BEGIN and
  before COMMIT loses the old user program. The factory sound remains available. A loader killed after
  COMMIT leaves the new dormant image installed. A command pending at QUIET can be canceled.

## Factory sound

The boot profile must support the eight [existing control blocks](../../compiler/runtime/include/cons32.h#L107-L116),
including simultaneous gate changes, oscillator and envelope readback. The compatibility target is
[cons32_voice](../../fpga/sound/cons32_voice.sv) and [cons32_envelope](../../fpga/sound/cons32_envelope.sv).
The factory routine may use private assistance for envelope counters, ring sync and readback. It shares
the arithmetic hardware. A second bank of eight always-present oscillators defeats the area objective.
Factory implementation details are private. Uploaded programs cannot select privileged factory operations.

At each tick snapshot all eight controls. Consume control changes in acceptance order, including short gate
pulses between samples. Preserve every intermediate change to GATE, AD and SR, including writes
that restore the previous value before the next tick. Maintain envelope stage and count at the
16 MHz port or provide equivalent behavior. A final control snapshot alone loses these transitions.
The 32-word user batch limit never applies to factory writes.

Compute advanced phases and rise edges for all eight voices, then synchronized
phases and signs, then the selected triangle, saw, pulse or noise waveform. Voice 7 precedes voice 0.
Use build 51 envelope transitions. For a selected waveform set w = (wave12 − 2048) × 16.
For an inactive or unsupported selection set w = 0. Define scale(x,g) = floor(x × g / 256)
for an unsigned byte gain. Compute a = scale(scale(w,envelope),volume). A filtered voice
contributes a only to the mono send. Otherwise add scale(a,255 − pan) to dry left and
scale(a,pan) to dry right. Preserve each truncation, including for negative inputs.

Publish the envelope byte and waveform bits 11–4 for frame N on tick N+1.
A control write completing on tick N first affects frame N+1. Its contribution reaches the
GUS mix on tick N+2 and stereo output on tick N+3. Build 51 includes that write in frame N.
Factory control reads return the last accepted values. The DSP frame deadline also applies to factory mode.

Required regression callers include the direct [devices](../../examples/devices.s32) and
[display](../../examples/display.s32) examples, [LOGO](../../system/logo/main.c),
[ROBOMAZE](../../examples/lisp/robo-maze/bass.c), [RAILBALL](../../examples/railball/audio.c),
[soccer](../../examples/lisp/robo-soccer/music.c), BASIC, CREATE, MUSIC and
[SYNTHDEMO](../../system/sound/synthdemo.HC). A file named SID, OPL3 or YM2612 does not imply matching
a historical chip's timers, sample clocks or register side effects. Full chip compatibility needs
independent verification. There is no external delay line or GUS sample access in this ISA.

## Development tools and acceptance

The assembler emits the binary and an address map. The disassembler must produce a losslessly
reassemblable representation of all legal images, including table data and parameter defaults.
The cycle profiler reports V, L, issue count, unused slots, schedule per voice and high-water mark.
The emulator debugger steps one issue or one frame, with breakpoints by frame, voice and PC.
Inspect live state through the simulator. DSP revision 1 exposes COST and FAULT only for execution diagnostics.
No per-cycle debug port connects the CPU to DSP internal state.

The C17 simulator must model both clocks deterministically. A snapshot version supporting this profile
must save tick phase, selected mode, generations, command and batch ownership, discovery state, all local stores, in-flight
results, factory controls, pending output, pipeline progress and fault state. Reject incompatible snapshots
before mutation. Never interpret a build 51 snapshot as containing DSP state.

| Test | Required observation |
| --- | --- |
| Image and assembler | Bit-exact round-trip, CRC vector, malformed header, padding, endianness, invalid operands and 32 × 41 rejection |
| Numeric and scheduling | Independent oracle for [ISA vectors](../isa/synth-dsp-v1.md#review-vectors-and-patches), dependencies four clocks apart, every frame length and the last active voice |
| Discovery | Unchanged full-word ramp reads before and after probing, both W1C keys on build 51, interrupted probes, no capability reads on unsupported boards and unchanged MCP inspection |
| Bus | CPU and DMA writes, batch of 32 edits, a refused 33rd, same-index ordering, tick-edge race, full queue, exact refusal codes and no sample-long hold |
| Recovery | Kill during BEGIN and COMMIT, canceled APPLY, stale result, deadline miss, reset during PRIMING, unchanged PCM and no graphics reset |
| Persistence | LOAD returns to shell, next task selects the same image, old owner goes silent on HOLD, replacement detected on resume, legacy app works afterwards |
| Audio | Compare dry L/R and mono send before master, all 12 PCM voices interpolating with loop/ramp events, 441 consecutive sample intervals and [the CPU audio test](../../fpga/test/compact/audio_program.py) |
| Factory | Repeated gate edges and AD/SR rewrites within one tick, tick-coincident writes, all eight readbacks, ring wrap from voice 7 to 0 and mixer truncation compared against build 51 with documented latency |
| Physical | Fit both audio and whole board. Compare required and placed ALMs, DSPs and M10Ks separately. Require nonnegative setup and hold including transfers between 16 and 64 MHz |

Build 51 reference, Quartus Lite 23.1 seed 7, device 5CSEBA6U23I7, *Fitter Resource Utilization by Entity*.
The eight inclusive voice rows total 1,422.6 required ALMs, 1,462.2 placed and 1,358 registers.
Their envelopes already account for 605.2 required ALMs. The retained GUS including mixer and adapter is
1,228.3 ALMs, six M10Ks and one DSP. The surrounding endpoint alone adds 247.1 ALMs. The inclusive
endpoint is 2,897.9 ALMs after rounding. Compare the replacement's whole endpoint with that figure.

A provisional target is about 1,500 ALMs for synthesis, one extra multiplier and 10–14 additional M10Ks.
One possible estimate allocates one block each to user code, factory code, table, state, initial and live
parameters, then four to eight more to port replication, queues, contexts and snapshots. Port shapes,
factory compatibility cost and timing may change this substantially. These are engineering targets only.
