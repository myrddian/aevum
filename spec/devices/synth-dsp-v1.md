<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact programmable synthesizer v1

**Status — implemented, and extended by [revision 2](synth-dsp-v2.md),** under
[ADR 0060](../../archive/adr/0060-programmable-synthesis.md). Revision 1 identifies this DSP.
[Compact build 51](mister-compact-v2.md#sound) and its matching emulator lack these DSP ports and instructions.
The [revision 2 standalone RTL](synth-dsp-v2.md) implements this payload alongside the extended audio format.
Read this with the [DSP ISA](../isa/synth-dsp-v1.md) and [image and ownership ABI](../abi/synth-dsp-v1.md).

A guest can install a synthesis algorithm, play it using its own logical parameters, then switch back to
the eight-voice factory synthesizer. The twelve PCM voices remain available in either mode. A patch can
trade voice count for work per voice. Thirty-two simple synth voices plus twelve PCM voices is the target.

## Reference systems and design choice

| Reference evidence | Decision for CONS-32 |
| --- | --- |
| [Analog Devices ADAU1701, Rev. C, pp. 29–30, 37–39](https://www.analog.com/media/en/technical-documentation/data-sheets/ADAU1701.pdf) has a fixed per-sample program, separate parameters and a five-word safeload mechanism that consumes program cycles. | Primary model. Budget all work against the shortest sample, reserve time for coherent parameter changes and load code while stopped. Repeat one body over voices to reduce program memory. |
| [Spin Semiconductor FV-1 architecture](https://spinsemi.com/knowledge_base/arch.html) describes 128 processing cycles per sample, 32-bit instructions and programs selected from ROM or EEPROM. | Keep a permanent factory sound and one replaceable device-local program. Use the guest filesystem to distribute sounds. |
| [Linux EMU10K1 FX8010 interface](https://github.com/torvalds/linux/blob/master/include/uapi/sound/emu10k1.h#L25-L56) exposes fixed-point multiply operations with different overflow semantics. | Define phase wrapping, sample saturation and accumulator rounding separately. |
| [MAME's SCSP DSP model](https://github.com/mamedev/mame/blob/master/src/devices/sound/scspdsp.cpp#L76-L164) shows a stepped program receiving mixer inputs. This is emulator evidence. | Put the programmable stage on the synthesis side of the mixer. A bad program cannot intercept, block or replace PCM samples. |
| [Access Virus TI](https://www.virus.info/virusti/specs) uses two DSP cores. The [hardware comparison](https://theusualsuspects.io/technical/osirus-c) identifies two [24-bit DSP56367s](https://www.nxp.com/products/DSP56367) in the original TI. | Use programmable voices with a cost per patch. CONS-32 defines a single core and its own fixed-point arithmetic. |

The addresses, opcodes, widths and scheduling rules below define the CONS-32 device.
No external firmware, implementation or instruction encoding is required.

## Boundaries

```text
32-bit CPU bus (CPU or either list)
           |
   F005Bxxx audio endpoint at 16 MHz
           |                           |
       PCM registers            synth control and data ports
           |                           |
  12-voice GUS <-> sample RAM    64 MHz local DSP + local RAM
           |                           |
      PCM feed                 dry L, dry R, filter send
           +-----------> existing mixer <---------+
                              |
                   filter, master, stereo out
```

Keep [the PCM scanner](../../fpga/sound/compact/gus12.sv), its 4 MiB sample allocation, interpolation,
loops, ramps, IRQ 5, SDRAM adapter and timing. Only the synthesis contribution changes.
The DSP has no master port, CPU memory address, DMA request, video link or sample-RAM access.
A list can issue ordinary CPU-bus stores with the same acceptance semantics as the CPU.
Use the PLL's existing
64 MHz output, independent of graphics ready, reset and stalls. No new board pins.

The internal sample interface carries one tick event toward the DSP and one tagged result back.
Each result contains three signed 22-bit sums in [mixer units](../../fpga/sound/compact/gus_mix.sv),
dry left, dry right and mono filter send. Add them once at PCM mix start, retaining them across a delayed
start. Skip the old eight-oscillator scan. Keep filter, master and saturation order unchanged.
Each DSP sum is clamped to 21 signed bits. Adding 12 signed 16-bit PCM contributions fits 22 signed bits.
A synth fault suppresses its next contribution. An already published sample and existing filter tail can remain audible.

### Sample deadline

The [board PLL](../../fpga/mister/compact/emu.sv) and [audio endpoint](../../fpga/mister/compact/cons32_machine.sv)
currently use 16 MHz for the GUS and 128 MHz for its memory service.
A 16 MHz phase accumulator initially zero adds 441 each clock and subtracts 160,000 on overflow.
In 160,000 CPU clocks there are 441 samples, 83 intervals of 362 clocks and 358 of 363.
At 64 MHz this gives **1,448 or 1,452 clocks**. Drive scheduling from these same sample events.
The DSP never generates another free-running sample clock.

| 64 MHz clock indices from the 16 MHz tick | Allocation in running mode |
| --- | --- |
| 0–15 | Transfer the tick and frame descriptor |
| 16–79 | Apply up to 32 parameter writes, two clocks each |
| 80–1359 | Up to 1,280 instruction issues. Unused slots are idle |
| 1360–1391 | Drain the pipeline, reduce and clamp sums |
| 1392–1423 | Return the result and completion tag |
| 1424–1447 | Guard. Longer periods have four more idle clocks |

At tick N select all committed controls from **before** that edge. A guest transaction completing
on N enters the following frame. Launch frame N. Capture its valid result by tick N+1 for the PCM mix
starting then. GUS publishes that mix on tick N+2. This adds one tick of synth latency relative to build 51.
PCM retains its existing latency. Deselected or initializing synth sources contribute zero.

The related clocks remain timed. Register control and sample events in their source domains.
One implementation uses event toggles, synchronized local reset release and stable data until acknowledgement.
The receiver must reject a stale completion after cancellation, missed deadline or reset.
No multibit asynchronous sampling or timing exceptions to conceal a failing data path.
The exact clock crossing implementation is private to the endpoint.

## Discovery and bus contract

First use the [existing compact probe](mister-compact-v2.md#identification-and-memory).
Keep SYSTEM_FEATURES exactly 24 (8 before the I/O adapter of peripherals v15). Build 51 can fault on an unmapped ID address.
The kernel queries the following sequence **once at boot**, before starting any sound owners,
DMA lists or interrupt handlers, and caches the result for this machine session.
Never run the query concurrently with a sound client.

1. Write `44535000` then `BA5E1000` as full words to compact RAMP_STATUS at `F005B01C`.
2. Read the same address once. The DSP-capable endpoint returns `44531000 OR ramp_status[11:0]`.
   Only if the result masked with `FFFFF000` equals `44531000` may the kernel read the DSP ID.
   Publish support only when ID also matches. Otherwise keep using the original compact sound path.
3. No query changes pending ramp events. Build 51 acknowledges both writes and ignores their upper bits.
   The low twelve bits written are zero, so its read returns the original 12-bit status.
   See [the existing read and acknowledge logic](../../fpga/sound/compact/gus12.sv).

Implement this as three local states, idle, first key and armed. The first key advances idle to first key.
Only the second key advances first key to armed. Only a full-word status read in armed returns the signature.
Every other completed audio transaction, including the signature read, returns the detector to idle.
Reset clears it. Other devices' bus activity is irrelevant. A held request counts on its completion edge only.
Canceling the query is the only allowed side effect of an intervening refused access. All ordinary status reads
and writes outside this reserved sequence retain their exact build 51 behavior, including full-word reads.
Use ordinary MMIO transactions for the query. A nonintrusive debugger peek always returns plain flags
and must neither advance nor consume the sequence.

All addresses below are hexadecimal byte offsets from `F005B000`. Use aligned full 32-bit words.
New DSP words respond on the first ordinary sound bus response edge. A successful write changes state once at READY.
No CPU wait for the next tick or the end of a DSP scan. A rejected operation changes no DSP state apart from canceling a partial query.
Unmapped offsets and misalignment use the existing bus error rules.
For mapped words use [the standard refusal codes](../bus/memory-v6.md) in this priority order,
Width (2), Direction (1), Value (3), Busy (4), Full (5). Value covers reserved bits, illegal command,
out-of-range fields and inconsistent complete descriptors. Busy covers wrong state or outstanding work.
Full covers a full parameter batch. Dynamic checks use the pre-edge state. Reads return the pre-edge value.
Ordinary guest writes must use the existing checked MMIO convention when retrying a refusal is possible.

| Offset | Access | Meaning |
| --- | --- | --- |
| 400–5FF | Existing | Factory synth registers with their original holes, widths and directions |
| 600 | R | ID = `44535001`, major version 1 |
| 604 | W | COMMAND, numeric code in bits 7–0 |
| 608 | R | STATUS as defined below |
| 60C | R | Active installed generation. Zero means no valid uploaded program |
| 610 | RW | SHAPE. Write once per upload after BEGIN. Read the staged shape while loading, otherwise the installed shape or zero |
| 614 | W | IMAGE, sequential upload of normalized words |
| 618 | W | PARAM, bits 31–24 absolute word index, bits 23–0 value |
| 61C | R | COUNTS, bits 10–0 upload cursor, bits 21–16 staged parameter count |
| 620 | R | COST, bits 10–0 last completed issue count, bits 26–16 maximum since RUN |
| 624 | R | FAULT, bits 7–0 reason, bits 15–8 PC, bits 20–16 voice index |
| 628 | R | FRAME, low 32 bits of the GUS tick count since machine reset |
| 62C | RW | PATCH_ID, nonzero 32-bit logical parameter ABI ID. Same access rules as SHAPE |

Unspecified bits read zero and must be written zero. STATUS bits 2–0 are FACTORY 0, STOPPED 1,
LOADING 2, PRIMING 3, RUNNING 4 or FAULTED 5. Bit 3 is image valid, bit 4 is a pending command,
bit 5 is a sealed parameter batch awaiting consumption. Bits 31–16 are a command completion sequence,
initially zero and incremented modulo 65,536 on completion. Commands that finish on acceptance increment it
on that edge. A caller may poll the sequence and check the resulting state. Status reads have no side effects.

### Commands and state transitions

Only one command may be pending. While pending only reads and QUIET are accepted in the DSP registers.
Evaluate structural errors before Busy. State-dependent checks apply only in the relevant state.
PCM accesses and factory register accesses follow their own state rules. Same-edge CPU writes cannot change a command already selected at a tick.

| Code | Name | Rule and effect |
| ---: | --- | --- |
| 1 | STOP | From FACTORY, RUNNING, FAULTED or STOPPED. At the next tick enter STOPPED, silence the selected synth and discard pending parameter edits. Preserve committed image and fault record |
| 2 | BEGIN | From STOPPED. Immediately invalidate the prior image, clear staged metadata and cursor, enter LOADING |
| 3 | COMMIT | From LOADING with both metadata words written and exactly 1,024 IMAGE words. At the next tick mark image valid, advance generation, clear fault and enter STOPPED |
| 4 | RUN | From STOPPED or FACTORY with a valid image. Select user code and enter PRIMING on the next tick. At the following tick start frame zero, clear COST and fault and enter RUNNING. Complete then |
| 5 | APPLY | From RUNNING with 1–32 staged words. Seal the batch immediately. At the next tick transfer the batch into private DSP custody, clear the host count and complete. All words affect that frame |
| 6 | QUIET | From any state. Cancel pending commands, discard incomplete uploads and batches, clear execution and silence all synth controls. Enter STOPPED at the next tick. Preserve committed image and last fault |
| 7 | RESTORE | From any state with no command pending. At the next tick discard incomplete work, clear factory runtime and controls and select silent FACTORY. Keep any valid user image |
| 8 | DROP | From STOPPED. Immediately invalidate the installed image, including its ID and shape |

QUIET supersedes an earlier pending command without an extra sequence increment. Repeated pending QUIET
is idempotent. Suppress a canceled result before mixing it. A command accepted on a tick applies after that
tick's already selected action. If a new QUIET coincides with an earlier command completing on that edge,
complete the earlier command and execute QUIET on the next tick. If a just-detected fault collides with a pending APPLY, cancel APPLY and
complete its sequence with FAULTED visible. STOP, RESTORE and QUIET take priority over a simultaneous fault
while retaining its diagnostic. If APPLY or PARAM is accepted on the fault-reporting edge, discard its edits. Complete that APPLY with
FAULTED visible rather than leaving a pending command. Reset has highest priority.

Write SHAPE, then PATCH_ID, then IMAGE in LOADING. Out-of-order writes are Busy.
Malformed SHAPE, zero ID and a 1,025th word are Value. The cursor counts only successful payload words.
See [the image layout](../abi/synth-dsp-v1.md#image-format). Generation uses a private 32-bit counter initially
zero that advances only on COMMIT and skips zero on wrap. Invalidating an image hides its generation.
PRIMING copies 256 initial parameters and zeros 256 state words, with output muted.
PARAM is legal only while RUNNING. An absolute index outside the selected voice records is Value.
Apply edits in acceptance order, last write wins. The hardware can exchange two short batch buffers on the tick.
The DSP never reads a parameter while the CPU writes it.
A successful frame updates COST when its result is accepted at the next tick.
An invalid or canceled frame leaves COST unchanged.
Discard unsealed edits on leaving RUNNING. Hold the cursor at 1,024 after COMMIT and through subsequent
playback, at zero with no valid image outside LOADING. Zero the staged metadata on BEGIN.
Read unwritten metadata as zero. COMMIT with missing metadata or fewer than 1,024 words
in LOADING is Value. An IMAGE write after the last word is Value even while a COMMIT is pending.
Reset clears COST. Retain the last user COST across STOP and RESTORE until the next successful RUN.
In FACTORY the user command and batch registers remain accessible under the rules above.

While STOP, QUIET, RUN or RESTORE is pending in FACTORY, legacy writes receive Busy.
Mode changes can discard pending audio. On a tick entering FACTORY, its registers do not accept writes until the following CPU edge.

Machine reset selects silent FACTORY and invalidates user code, all counters, faults and pending operations.
Legacy writes outside FACTORY receive Busy and valid legacy reads return zero. Existing PCM writes bypass
this selector. See [kernel release rules](../abi/synth-dsp-v1.md#ownership-and-persistence) before enabling this profile.

### Fault containment

Validate file syntax and full instruction streams in software. Check SHAPE bounds and upload count on
the bus. Hardware checks only issued instructions and the deadline. Reasons are 0 none, 1 illegal opcode
or reserved encoding, 2 invalid local operand or index, 3 missed deadline.
Capture the earliest fault in issue order. A deadline with no earlier fault records PC and voice zero.
For a single instruction with multiple violations, reason 1 precedes reason 2.
A factory deadline miss also enters FAULTED. Use RESTORE to restart the factory instrument.
Discard the entire synth result, stop execution, discard uncommitted edits and enter FAULTED at the next
sample boundary. Subsequent synth contributions are zero until recovery. Preserve code, PCM, filter state,
master gain and PCM IRQ delivery. Faults never reset the machine or assert a new device interrupt.
Partial synthesis state is inaccessible and cleared before the next RUN.
