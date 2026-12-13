<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Two lists sharing a sequencer under CPU load

13 December 2026 · CONS-32 at `3ead7400` plus the local experiment.
Run `PATH="/usr/bin:$PATH" make bench-seq-pair bench-seq-load` from the repository root.
[Model](../../tests/benchmarks/seqpair/pair.c) · [CPU and sound replay](../../tests/benchmarks/seqpair/reference.c)
· [Contention cases](../../tests/benchmarks/seqpair/main.c) · [State search](../../tests/benchmarks/seqpair/search.c)

**Two independently waiting lists can share a transfer engine and meet the
existing timing promises once armed.** A busy CPU can prevent either list
from arming under ordinary arbitration. With a shared 16-edge fallback,
two cold WAIT/action pairs have a bounded preparation time under bus v9.
[Guest impact](#live-guest-impact) depends on how much idle time the CPU has. The study uses [v12 timing](../../spec/devices/mmio-v12.md#wait-and-timing)
and [bus v9](../../spec/bus/memory-v9.md#refresh) at 16 MHz. It changes no RTL,
bus policy, guest ABI, snapshots or production C model.

## What must remain independent

```text
  slot A   PC, fetch phase, deadline, action, event bits ─┐
                                                         ├─ shared decode and word transfer
  slot B   PC, fetch phase, deadline, action, event bits ─┘        |
       |                                                          v
       +─ local SIGNAL on the qualifying edge            CPU bus arbitration
                                                         one transaction latch
                                                         A[31:0] and D[31:0]
```

One returned instruction word can enter the decoder per edge. WAIT and its
adjacent action together require four RAM reads. Keep the deadline and action
available while the other slot owns a transfer. Both local events must be able
to fire on one edge. Two simultaneously armed SIGNALs fired together at edge 12.
A scheduled MOVE must be selectable at release even if the other slot is in
the middle of COPY. Retain the held word and progress across the interruption.
The model represents an in-progress COPY at its read or write boundary.

Only one external bus transaction can be active. A response can free the latch
for timed issue on that edge. A normal list read needs an unoccupied edge
under [ordinary arbitration](../../spec/bus/memory-v8.md#issue-priority).
Serve at most eight normal grants per visit. Keep the single timed reservation
and the 16-edge minimum between admitted releases. A generic WAIT followed by
MOVE has priority over prefetch only. Under continuous CPU data requests it
was still pending at edge 4,096. The companion SIGNAL fired at edge 1.

## Why the armed deadline holds

Let R be the requested release edge of a valid, uncancelled timed sound MOVE.
An existing CPU access can occupy at most three presented edges, with READY by
R+2. A previously issued sequencer RAM access can take at most two. At the
first free arbitration, a forced refresh can deny everyone for one edge.
The next refresh is at least 64 edges away. The reserved write then outranks
all new requests, issues by R+3 and commits one edge later. **R+4 is the
latest commit, five advancing edges inclusive, inside the R through R+11
contract.** R specifies when arbitration can start.

| Already on the bus at R | Cases | Latest commit | Outside window |
| --- | ---: | ---: | ---: |
| Nothing | 690 | R+2 | 0 |
| CPU access, 1–3 response edges left | 2,070 | R+4 | 0 |
| COPY read, 1–2 left | 1,380 | R+3 | 0 |
| COPY write, 1–2 left | 1,380 | R+3 | 0 |

The sweep covers both slots, refresh ages 0–114, all residual durations above
and continuous CPU demand of each fixed duration 1–3. It includes conservative
age and port combinations that may be unreachable together. Each row counts test cases. With a ROM read in flight, the live C machine
also reproduced the worst alignment by setting refresh age to 109 just before R.

| Edge | What happened |
| --- | --- |
| 131 = R | First ROM presentation. Slot B set its SIGNAL. Slot A's timed write became eligible. |
| 132 | ROM retained the bus. |
| 133 | ROM returned READY. Refresh prevented new issue. |
| 134 | Slot A issued its write ahead of the CPU. |
| 135 | The sound register changed on READY. |

This reasoning assumes an advancing machine, valid endpoint timing, independent
event recognition and a prepared timed action that needs no new decode at R.
If an implementation locks the executor for a whole COPY, polls only one
deadline per cycle or adds bubbles, revisit the bound. Physical SDRAM timing,
clock crossings and fitted area remain unmeasured.

## Which sample heard the change

The C machine executed a repeating LOAD/JUMP program against RAM or ROM.
Two full v12 lists ran simultaneously. One used mode 5 to alternate a sustained
voice's volume every fourth sample. The other set a local SIGNAL on each
release. The fixture observed the first changed PCM sample and acknowledged
each event directly. The smaller scheduling model replayed the CPU issues,
checking refresh age, arm state and action retirement against the live lists.
The CPU loop leaves gaps. The synthetic saturation cases above and below
cover the stronger adversary.

| CPU read loop | Release before target mix | CPU reads | Exact SIGNALs | Worst write | Wrong sample |
| --- | ---: | ---: | ---: | ---: | ---: |
| RAM | 12 edges | 92,713 | 256/256 | R+2 | 0/256 |
| ROM | 12 edges | 74,177 | 256/256 | R+3 | 0/256 |
| RAM | 1 edge | 92,713 | 256/256 | R+2 | 86/256 |
| ROM | 1 edge | 74,177 | 256/256 | R+3 | 128/256 |

Use the live mixer phase to schedule release at T−12 for sample T. Preserve
the voice configuration through the mix. The fixture uses a known reset phase.
Full v12 mode 6 computes the release from the live accumulator. The
[compact clock-wait option](../adr/0043-copy-only-fpga.md#command-timing-checks)
supports modes 0 and 5. Its default build omits WAIT.

## Getting to ARMED

With a CPU request at every arbitration and no priority for instruction
fetch, all 690 cold trials missed the edge-512 target. Neither list obtained
a word. Increasing the lead alone cannot fix starvation.

Scavenge first. Start one shared timer when instruction fetch becomes
runnable. Every instruction grant, including a free one, restarts the timer.
On edge P without progress, let one pending instruction read outrank new CPU
issues. Hold eligibility through any outstanding response, forced refresh or
reserved write. Count a grant on a genuinely free edge as scavenged even at
the threshold. COPY payload and ordinary MOVE never inherit this priority.
The timer does not accumulate credit while both contexts sleep.

| Threshold P | States searched under v9 | Both armed by | Earliest safe shared R |
| --- | ---: | ---: | ---: |
| 8 | 25,883 | 83 | 84 |
| 16 | 54,523 | 147 | 148 |
| 32 | 111,803 | 276 | 277 |

The search starts at edge zero with two valid WAIT/action pairs ready to
fetch, one SIGNAL and one timed MOVE, no earlier reservation or other work.
It enumerates refresh ages, residual CPU durations and every initial timer
phase. Each edge offers no CPU request or a transaction lasting 1, 2 or 3
response edges. A speculative read can also be discarded before READY.
With four reads per slot the order is fixed. Memoize completed reads,
refresh age, outstanding beat and time until priority. Replay a longest
path with the timed action second. Arming it on R fails. R−1 succeeds.

At 16 MHz **make both pairs runnable at least 148 edges before R**, or
160 edges (10 µs) before the target mix T with R = T−12. This excludes
software setup, earlier commands, competing DMA and the time to discover
a deadline in an unfetched list. It assumes the stated bus response bounds,
refresh by age 115 and no additional decoder stalls.

**The cutoff depends on refresh.** A separate unrestricted search at
P=16 allows a speculative cancellation every edge. Its witness reaches
age 126 with 13 discards, arms at 148 and requires R=149. That path
violates v9. The [cancellation experiment](#prefetch-cancellation-and-refresh)
below shows how the live C CPU can exceed the age limit even without DMA.
The unrestricted search is a stress control. It does not establish a new
contract.

At P=16 all 11,040 fixed-duration saturation runs delivered both actions.
Across the 523-edge window, CPU issues fell by 3.22–3.28% versus no lists.
This includes eight fetches and one write. It is specific to that workload.
At continuous priority demand, two occupied RAM response edges per 16 edges
alone can consume 12.5% of bus time.

## Two timed writers

A second MOVE trying to arm while the first owns the reservation is refused
even with releases 64 edges apart. Under current rules, start the second
arm after the first retires and observe the cooldown. The fixture makes B
runnable on the edge after A commits, with no CPU setup overhead.

| Saturated CPU, A prearmed | B delivered |
| --- | ---: |
| Releases 96 apart, ordinary fetch | 0/345 |
| Releases 16 apart, P=16 | 0/5,520 |
| Releases 96 apart, P=16 | 5,520/5,520 |

The 16-edge spacing is an admission rule. It gives no guarantee for the
four fetches needed by B. A late arm must suppress the write.

## Live guest impact

[Host runner](../../tools/seqload/main.odin) · [Bus adapter](../../tests/benchmarks/seqload/live.c)

The runner clones each warmed V2 machine and advances the real CPU and
devices for 8,000,000 guest edges (0.5 s) per policy. Robo-Soccer warms
for 480 blanks on the oracle, FLUX affine for 180 on the oracle and FLUX
tunnel for 180 on minimum TRAM. Mode 0 adds no traffic. Mode 1 scavenges
instruction reads. Mode 16 adds the fallback. Both list modes reserve the
same timed write once armed.

The two additional lists are synthetic. Each job injects eight instruction
reads, a local SIGNAL due at R and a timed sound write released at R, using
the live 44.1 kHz mixer phase. The adapter models their port occupancy and
denies CPU issue on contested edges. CPU execution, future requests, IRQs
and frame publications respond to the stalls. A one-edge CPU replay without
denial identifies displaced requests including prefetch. The adapter checks
issue agreement and refresh age on ordinary edges. It rejects guests with
their own active sequencer traffic. Guest RAM, audio registers and IRQs
receive no fixture writes. The live v12 sound check above covers actual PCM.
There is no physical DDR latency or FPGA timing measurement here.

A job misses if the SIGNAL misses R or the write has not committed by R+11.
Discard the expired job after that window and let any last read drain.
The tables in this section use the unmodified cancellation policy (guard 0).
The 148-edge and 340-edge runs each schedule 22,050 jobs per workload,
one per sample. The 1,400-edge run schedules 5,512 jobs, one per fourth
sample as in the sound fixture. Only complete windows count.

| Workload | Scavenge misses at 148 | At 340 | At 1,400 | P=16 misses across all three | P=16 prep p99 / max at 148 | Latest write at 148 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Robo-Soccer | 2,500 (11.3%) | 555 | 0 | 0 | 134 / 138 | R+3 |
| FLUX affine | 1,200 (5.4%) | 240 | 0 | 0 | 132 / 137 | R+2 |
| FLUX tunnel | 11,113 (50.4%) | 901 | 0 | 0 | 136 / 139 | R+3 |

CPU work at 148 edges is shown in baseline / scavenge / P=16 order.
Active edges exclude quiet interrupt wait. Frame counts use FRAME_PUBLISHED.

| Workload | Native dispatches | Active edges | Frames in each run |
| --- | ---: | ---: | ---: |
| Robo-Soccer | 438,832 / 438,832 / 438,832 | 1,183,435 / 1,188,019 / 1,204,911 | 30 |
| FLUX affine | 202,510 / 203,290 / 203,290 | 572,480 / 576,420 / 585,450 | 30 |
| FLUX tunnel | 1,750,242 / 1,735,886 / 1,715,709 | 4,995,118 / 4,989,571 / 4,999,406 | 24 |

The fallback costs 1.81% and 2.27% more active edges in the first two
workloads versus baseline. The tunnel dispatches 1.97% fewer instructions,
1.16% fewer than scavenging with missed deadlines. At 1,400 edges the
tunnel dispatch loss versus baseline falls to 0.58% with P=16 and 0.32%
scavenging. Both delivered all jobs there, but scavenging took as long
as 726, 642 and 670 edges respectively to prepare the two actions.

Each tight P=16 run fetched 176,400 words. A priority grant can reuse a
response edge without displacing a new CPU request. Conversely, even a
scavenged read can block a CPU issue on the following RAM wait edge.
Counts below include retries and prefetch, so they measure arbitration
conflicts rather than retired instructions.

| Workload | Scavenged | Priority grants | CPU denials on grant | During RAM wait | On timed issue |
| --- | ---: | ---: | ---: | ---: | ---: |
| Robo-Soccer | 91.34% | 15,276 | 11,333 | 19,182 | 2,286 |
| FLUX affine | 95.57% | 7,820 | 5,740 | 9,440 | 1,130 |
| FLUX tunnel | 58.90% | 72,504 | 55,563 | 84,615 | 8,977 |

## Prefetch cancellation and refresh

**Owner decision, 13 December 2026 — observation only.** Leave production
behaviour unchanged. No cancellation guard has been selected for the C
model or RTL. The 16-edge list preparation experiment is a separate question.

[Reproducer](../../tests/benchmarks/seqpair/cancel.c) ·
[Candidate guards](../../tests/benchmarks/seqpair/cancel.h) ·
[SDRAM slot replay](../../tests/benchmarks/seqpair/windows.c)

**A valid microprogram can starve refresh and produce a CPU snapshot
that fails to restore.** No sequencer activity, artificial CPU state
or injected refresh age is required. From reset, execute a single
microword that writes 4 to NPC and jumps to itself. Each retirement
flushes the previous speculative RAM read and requests the same address.

1. The [CPU edge](../../hardware/memory/machine_run.c) checks for forced
   refresh before execution. A first RAM presentation has no READY, so
   the latch looks occupied. The [list edge](../../hardware/cpu/list_bus.c)
   uses the same ordering.
2. [Writing NPC](../../hardware/cpu/fetch.c) discards that pending prefetch.
   [Retirement](../../hardware/cpu/sequencer.c) issues the next one. The
   edge had a presentation and cannot take a free refresh.
3. From edge 112 onward this repeats on every edge. At 115 the stored
   age first exceeds the [snapshot range](../../spec/snapshots/format-v19.md#cpu-block-v8).
   The [restore check](../../hardware/cpu/snapshot_contract.c) correctly
   rejects the state. Widening the snapshot field would hide the bug.

Each candidate changes only the bench. Guard 1 denies a replacement
prefetch once refresh is due. It settles the refresh on the cancellation
edge when the latch actually becomes free. An outstanding read that
survives the edge still owns the port. Guard 2 additionally inhibits
same-edge replacement on every first RAM presentation. Guard 3 applies
that extra inhibition only on consecutive first presentations of RAM
prefetches. It remembers one bit across advancing edges and clears it on reset.
A retained transaction continues normally under all three policies.

| CPU loop, 4,096 edges | Read starts | Guest refreshes | Maximum stored age | Restore at 111 / 115 |
| --- | ---: | ---: | ---: | --- |
| v8 control | 4,094 | 0 | 0 | yes / yes |
| v9 stock | 4,094 | 0 | 4,096 | yes / no |
| v9 guard 1 | 4,058 | 36 | 111 | yes / yes |
| v9 guard 2 | 2,047 | 36 | 111 | yes / yes |
| v9 guard 3 | 2,706 | 36 | 111 | yes / yes |

### Physical refresh opportunities

The [compact controller](../../fpga/memory/cons32_sdram.sv) alternates
two SDRAM chips. It seeks a free slot at phase 5 or 6 once its own
six-bit age reaches 54. A first RAM read has precedence. The
[MiSTer connection](../../fpga/mister/cons32_machine.sv) supplies
external bus age, so a replacement read can keep presenting age zero.
The guest v9 counter and this physical scheduler have different deadlines.

Replay the CPU loop's first-read signal at eight memory clocks per edge
with the sound port present and quiet, nine clocks per ACT or refresh,
64 initial scheduler ages and nine residual busy durations. Start both
gap counters at zero. Include intervals at both ends. The [chip test](../../fpga/test/sdram_chip.sv)
rejects gaps above 998 memory clocks. This isolates refresh opportunity
under continuous redirects. It does not simulate data return, real pins,
auxiliary contention, RTL timing or a fitted board.

| Policy | Minimum refresh commands | Longest gap on either chip, 128 MHz clocks | Overdue starts |
| --- | ---: | ---: | ---: |
| Stock | 0 | 32,768 | 576 / 576 |
| Deadline only | 18 | 3,584 | 576 / 576 |
| Space every cancellation | 75 | 877 | 0 / 576 |
| Space repeated cancellations | 75 | 877 | 0 / 576 |

### Cost on the V2 guests

In all three games guard 3 matched guard 1 on measured CPU work,
publishes and list delivery. Without injected lists, guard 3 took
30, 30 and 24 cancellation refreshes respectively. No game exceeded
stored age 113 under the stock policy or 112 with either guard.
With P=16 and 148 edges of preparation, each policy delivered all
22,050 jobs in each game. These deltas compare **against P=16 with
stock cancellation**, keeping the list traffic fixed.

| Workload | Guard 3 active edge change | Guard 3 native dispatch change | Guard 2 active edge change | Guard 2 native dispatch change |
| --- | ---: | ---: | ---: | ---: |
| Robo-Soccer | +57 | 0 | +12,194 | 0 |
| FLUX affine | −70 | 0 | +7,420 | 0 |
| FLUX tunnel | −44 | 0 | +5,371 | −21,862 (−1.27%) |

**Resource estimate.** The [bus](../../fpga/processor/cons32_bus.sv)
already knows ownership, READY and cancellation. The [CPU](../../fpga/processor/cons32_cpu.sv)
already gates prefetch. Relative to a v9 arbiter with deadline detection,
guard 1 adds control gating, guard 3 adds a single history bit and a
qualification of the prefetch enable. The shared P=16 timer needs four
saturating count bits if eligibility supplies the enable and the sixteenth
edge uses the saturated value. Budget the two list contexts separately.
The compact board still needs any guest v9 age state it lacks (seven bits
for 0–114). No second datapath, RAM block, multiplier or new address bus
is required by the guard. The exact ALM count and timing slack require a
fit. The interaction between grant and cancellation on the enable path
has yet to be checked for combinational loops.

**Open questions.** The microprogram reproduced the snapshot failure.
The three games stayed within the guest refresh limit. The scheduling
replay leaves open how both chips behave with simultaneous audio and DMA.
Guard 3 also raises a replay question. If its history bit changes guest
issue timing, can it be reconstructed at every restore boundary?

The two-list experiment assumes one executor, two waiting contexts, one
timed reservation and a shared P=16 fallback. Bulk transfers scavenge free
edges. Admission remains open because a generic instruction fetch cannot
know that its next word is a WAIT before reading it.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
