<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# AFTERGLOW instruction fetch

[Application results](ipc.md) · [Fetch RTL](../compact/cons32_fetch.sv) · [Cache RTL](../compact/cons32_icache.sv)

## Two-way instruction cache and graphics wait

These are 32 MHz split CPU RTL simulations with the same compiler, caller-save
ABI and 2 KiB write-back data cache. The cache-only run uses the original
guest disk. The last run rebuilds the guest with the new LIBG2. The two
new runs use the same Verilated machine. No FPGA timing or area result is
implied.

The [new instruction cache](integration.md) keeps 2 KiB capacity, adds a
second way and accepts up to four words per CSC reply. In the cache-only
comparison, the second way, tag-qualified invalidation and the
[16-byte reply](../../mister/csc-io.md#instruction-refills) are measured
together. The original tag-only test and trace estimates are below.

| Flips 14 to 38 (400 ms) | Original | Cache only | Cache and LIBG2 |
|---|---:|---:|---:|
| Native instructions | 4,531,548 | 6,467,736 | 898,009 |
| Full instruction ready on first demand | 70.14% | 92.70% | 90.59% |
| Fetch wait clocks | 4,863,940 | 1,820,275 | 495,334 |
| Fetch wait / elapsed | 38.00% | 14.22% | 3.87% |
| Fetch wait / awake | 38.00% | 14.22% | 24.79% |
| CPU asleep | 0.00% | 0.00% | 84.39% |
| IPC awake | 0.35403 | 0.50529 | 0.44951 |
| IPC elapsed | 0.35403 | 0.50529 | 0.07016 |
| Instruction requests to CSC | 1,618,833 | 480,145 | 98,186 |
| SDRAM bytes read | 2,501,264 | 2,113,584 | 937,776 |
| SDRAM bytes written | 86,032 | 119,044 | 45,676 |
| Lists published | 24 | 24 | 24 |
| Lists refused | 0 | 0 | 0 |
| Audio ticks | 17,640 | 17,640 | 17,640 |
| Missed audio scans | 0 | 0 | 0 |

All three runs published one list per refresh and changed the displayed
pixels 19 times over 24 intervals. All 25 picture hashes in this window
matched. During startup, the first changed picture was flip 8 at clock
68,212,012 in both new runs, down from 79,412,016 (350 ms sooner).
That flip alone differed from the old run. Its new hash matched the old
flip 9. The final 640 by 480 RGB capture matched byte for byte.

With the old guest, higher IPC allowed more passes through the yield
loop. With the updated driver the core slept for 337.6 ms of the 400 ms.
The active workload changed, so active IPC and hit rate include a smaller
share of repeated scheduler work. Of 495,334 remaining fetch-wait clocks,
235,532 went to outstanding memory service, 245,287 to request issue,
acceptance and reply, 12,254 to redirects and 2,261 to a busy port.
The 3.87% elapsed figure includes sleeping in the denominator. For a
continuously busy task the cache-only comparison better isolates the
hardware change.

### Waiting for the command processor

[LIBG2](../../../system/libg2/driver.c) checks the commit status and session
before sleeping and rechecks on wake. The first two retries stay local.
When two lists await publication, the inline command processor can wait
for vertical blank. Validation itself has no completion interrupt and a
refused list will never publish. In that case the driver requests a timer
wake with SleepEdges after 16,384 clocks (512 microseconds at 32 MHz).
The existing yield path covers unavailable sleep services. A caller with
interrupts masked polls. The timeout is 64 video frames and assumes the
display clock advances.

### Short tests and validation

The three short C loops took 41,396 clocks for 36,200 instructions
(0.8745 IPC), previously 41,472 (0.8729 IPC). ADD and compare remain at
one instruction per clock. The fixed loops already fit in the original
cache. The [cache test](../../test/compact/icache_test.sv) covers conflicts,
replacement, line crossings, wrap, partial refills, redirects, errors and
invalidation. The [write-back test](../../test/compact/writeback.c) exercises
modified code and DMA with dirty data.

On the compact emulator, one_frame, pipeline_60hz, prior_publication and
guard_refuses passed in isolation with both library versions. Three broader
LIBG2 probes failed with both versions at the same checks (frames/full_latch,
release and raw/scene_pairs). These probe failures remain open.

## Original playback sample

The caller-save compiler and split CPU with write-back data cache ran
AFTERGLOW from the normal session image. Simulated display flips 14 to 38
span 12,800,004 CPU clocks and 4,531,548 native admissions. The original
and instrumented runs agreed on CPU counts, waits, displayed pictures and
memory totals at both endpoints. The separate data-wait observer can sample
a cycle earlier or later at intermediate snapshots. The fetch profiler runs
in the dispatch counter's own process.

| First demand, excluding wrong predictions and retries | Hits | Attempts | Rate |
|---|---:|---:|---:|
| First word | 3,289,841 | 4,531,548 | 72.60% |
| Second word for 48-bit instructions | 337,262 | 561,911 | 60.02% |
| All required words | 3,627,103 | 5,093,459 | 71.21% |
| Entire instruction ready | 3,178,275 | 4,531,548 | 70.14% |
| Dispatch without a retry | 3,166,945 | 4,531,548 | 69.89% |
| CSC hits per accepted instruction request, including speculative requests | 1,530,770 | 1,618,833 | 94.56% |

The two banks look up adjacent words together. A wide instruction with two
missing words needs two separate responses. The CSC can fetch a 16-byte
line, but each CPU request returns one 32-bit word. A hit in the CSC
still pays the registered request and reply latency. There is no automatic
fill of the three other CPU words.

## Clock accounting

The existing counter measures the registered CPU waiting state. The profiler
classifies the preceding failed dispatch edge, so the two samples can differ
by one clock at an interval boundary. The 4,863,940 observed wait clocks
account for 38.00% of elapsed time. Of these, 5,582 coincided with an occupied
execution pipe. The categories below count mutually exclusive edges.

| Reason | Clocks | All CPU clocks |
|---|---:|---:|
| Register the missing word request | 1,366,321 | 10.67% |
| CSC accepts the request and checks its cache | 1,465,921 | 11.45% |
| Outstanding memory service | 502,496 | 3.93% |
| Receive word and fill instruction cache | 1,466,357 | 11.46% |
| Redirect or correction | 43,060 | 0.34% |
| Unable to start a refill yet | 19,723 | 0.15% |
| Other dispatch deferrals | 63 | <0.01% |

The measured window had no additional arbitration waits. Issue, acceptance
and reply account for 88.4% of fetch waits. Branch correction accounts for
0.89%. These costs cannot all be recovered by a faster SDRAM interface.

## Which code is competing for cache space?

Each of 24 calls to [commit_settle](../../../system/libg2/driver.c)
runs a check loop. A pending commit with sleeps enabled calls
[gfx_wait](../../../system/libg2/host.c#L38), which uses
[TaskYield](../../../kernel/sched.c#L354). The [scheduler](../../../kernel/sched.c#L189)
can enqueue the running task and select it again. The driver comment assumes
a bounded copy window. The [command processor](../../graphic/compact/cons32_cp.sv#L15)
also waits for the previous run to finish before it can start checking a
new list. The CPU trace does not distinguish the individual hardware
reasons for a pending status.

For this image, the kernel text starts at 0x00c93000 and guest text at
0x00045000. Counting from the first instruction of commit_settle through
its RET, including intervening calls and interrupts, gave 8,448 commit
checks, 8,424 yields and 3,969,324 admissions (87.6%). This interval
contained 1,206,889 of the 1,353,273 incomplete first instruction lookups
(89.2%). These are dynamic counts, not exclusive function timing.

The 512 cache slots use address bits 10 through 2. For example, 0x00ca1250
in sched_ready and 0x00ca2250 in kernel_unlock both use slot 148.
The latter replaced the former 8,424 times. In all, 1,426,178 of 1,610,323
fills replaced another valid tag. CPU stores invalidated 184,146 resident
words with unrelated tags. No matching code store or DMA invalidation
occurred in this interval. Of all fills, 1,220,096 followed the preceding
fill by four bytes.

## Experiments

A simulation-only extra copy of the tags qualified store invalidations.
It retained the 2 KiB direct mapping. Complete instruction hits rose from
70.14% to 71.91%, wait time fell from 38.00% to 36.62%, and IPC rose from
0.3540 to 0.3619. The 25 sampled picture hashes agreed, with 24 publications
and no refusals in either run. This experiment has no placement or timing
result and makes no change to the CPU RTL in the checkout.

The table below replays the same admitted instructions in order with LRU
replacement. The simulator warms the model over flips 10 through 14.
It assumes demand fills, no speculative overlap and no penalty for a
multiword fill. Rates describe complete instructions already resident.
Compare rows within this table. The demand-only baseline differs from
the live RTL because the real frontend can request a word before dispatch.

| Capacity | Ways | Fill | Store invalidation | Modeled hit rate |
|---|---:|---:|---|---:|
| 2 KiB | 1 | 4 B | Index | 67.21% |
| 2 KiB | 1 | 4 B | Tag | 69.00% |
| 2 KiB | 2 | 4 B | Tag | 84.69% |
| 2 KiB | 1 | 16 B | Tag | 86.78% |
| 2 KiB | 2 | 16 B | Tag | 92.53% |
| 4 KiB | 2 | 16 B | Tag | 97.37% |

## Reproduction

Run the [contention test](../../test/compact/test.sh) with PLAYBACK=1
and the guest, disk and output paths described in [ipc.md](ipc.md).
The test runs both reporters. To repeat just the fetch analysis, run

```sh
python3 -B fpga/test/compact/fetch_profile.py "$IPC_OUT/AFTERGLOW-contention.log"
```

For a detailed trace, pass +fetch_trace alongside +playback to the
Verilated executable in a retained working directory. The trace starts
at flip 10. B marks a decimal flip, A records the hexadecimal PC, opcode
and flags (retry, wide, first hit, second hit from bit 3 down to 0).
F, S and D mark fills, CPU store snoops and DMA invalidations respectively.
