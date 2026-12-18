<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 74 · CSC block COPY and CPU bandwidth

Verilator simulation at 32 MHz CPU and CSC, 96 MHz SDRAM. No fit,
post-route timing or board measurements. The [build 73 control](compact-73.md)
uses the same memory controller, microcode, addresses and timing windows.

## COPY

The [CSC](../../fpga/processor/compact/cons32_csc.sv) accepts one pair of RAM
addresses per eligible 16-byte line. Each list's address generator retains
its descriptor and counts committed words. The CSC holds a line while the
ordered MEM port owns the preceding posted write. Source reads bypass
cache allocation. Every successful line store updates all four cache words
and waits for the CPU snoop before advancing progress. A CPU cache hit can
retire during the read. Other accepted requests wait in the normal CPU slot.
See [the contract](../../fpga/mister/csc-io.md#list-scheduling-and-coherence).

| Operation | 73 clocks | 74 clocks | 73 MB/s | 74 MB/s |
|---|---:|---:|---:|---:|
| CPU MOVEW alone | 154515 | 154515 | 13.57 | 13.57 |
| CPU with one list | 171451 | 164990 | 12.23 | 12.71 |
| CPU with two lists | 188516 | 175467 | 11.12 | 11.95 |
| One list | 24715 | 12530 | 21.21 | 41.84 |
| Two lists combined | 49515 | 25087 | 21.18 | 41.80 |
| One list during MOVEW | 26083 | 15095 | 20.10 | 34.73 |
| Both lists during MOVEW | 52300 | 30223 | 20.05 | 34.69 |

Payload is counted once, in decimal MB/s. CPU copies 64 KiB, each list
16 KiB. CPU and DMA timing windows differ. The direct controller took
33139 memory clocks for 16 KiB (47.46 MB/s). One list achieves 88.2%
of that rate. The initial implementation returned to normal arbitration
after every line and took 15516 clocks. The final version offers the
next paired grant on the edge after snoop completion.

One list committed 1032 operations, including eight instruction and
descriptor words. All 1024 line reads and 1024 writes were checked.
Of 12530 clocks, 8346 ran from grant to source response, 1024 from
response to posted write, 2048 from write to snoop acknowledgement, and
1043 between lines. The remaining 69 cover setup and termination.
Swapped endpoints crossing the chip boundary took 195 clocks for
17 words. Different alignment offsets stayed scalar at 454 clocks.

Round robin alternated on all 2058 contested grants in each two-list
test. With MOVEW and both lists, the longest gap between list grants
was 26 clocks including the previous transfer. The longest pending wait
with neither list owning service was 11 clocks (14 with one list).
These are measurements, not worst-case guarantees.

The synthetic PCM test adds one read every 90 memory clocks during the
two-list MOVEW run. All 1157 replies matched. Maximum request-to-reply
time was 48 memory clocks (0.50 µs). Combined DMA fell to 30.22 MB/s
and CPU MOVEW to 11.66 MB/s. Peak pending wait reached **18 CSC clocks**,
exceeding the 16-clock target. Peak CPU acceptance-to-response time
rose from 24 to 29 clocks. PCM stress uses a test-only port override
on the idle sound bus. The separate CPU integration test exercises real
PCM, DSP, both lists and stalled graphics MMIO.

## CPU execution outside MOVEW

The [observer](../../fpga/test/compact/cpu_profile.svh) counts native admissions,
microinstruction retirement, CPU requests and physical column commands.
The kernel window starts after reset and covers 2.5 million clocks of
early boot (78.125 ms). No DMA, PCM or interrupt sleep occurred. The C rows
subtract 20 iterations from 220 to remove startup and shared setup.
All six programs halted with their expected result.

| Workload | Native MIPS | Clocks/instruction | CPU RAM MB/s | SDRAM MB/s | Fetch wait | Data wait |
|---|---:|---:|---:|---:|---:|---:|
| Kernel startup | 11.03 | 2.90 | 42.97 | 4.46 | 8.53% | 29.20% |
| C loader instruction walk | 13.87 | 2.31 | 42.88 | 1.26 | 13.79% | 17.24% |
| C Lisp bitmap lookup | 14.83 | 2.16 | 53.78 | 3.75 | 15.96% | 23.21% |
| C ELF relocation check | 12.13 | 2.64 | 47.16 | 3.59 | 9.14% | 27.71% |

CPU RAM traffic counts four bytes per accepted read including speculation,
plus enabled write bytes. Physical traffic counts four bytes per BL2 read
command and two per write including masked lanes and speculative fills.
Both figures count reads and writes. COPY rates above count payload once.

The kernel issued 545913 fetch reads (545092 hits), 247573 data reads
(239250 hits), 50212 stores (183415 enabled bytes) and 2662 MMIO requests.
The SDRAM pins carried 147968 read bytes and 200848 write bytes including
807 speculative line reads. The 862039 native admissions required
1554922 retiring microinstructions. At one microinstruction per clock
that mix has an ideal limit of 17.74 MIPS. Actual clock use follows.

| Exclusive category | Clocks |
|---|---:|
| Retiring microinstructions | 1554922 |
| Waiting for native dispatch | 213307 |
| Starting explicit CPU access | 300447 |
| Waiting behind instruction fetch during an explicit access | 73903 |
| Waiting for RAM read replies | 294696 |
| Waiting for RAM store replies | 50212 |
| Waiting for MMIO replies | 10650 |
| Operand preparation | 1862 |
| Other | 1 |

Only 109769 of the 943215 fetch and data wait clocks coincided with
an active CSC MEM request. Coincidence does not prove causation. Even
charging one reply wait per RAM read leaves 47123 additional waits,
or 5.66 per data miss averaged across this sample. The exact latency
of individual misses varies. A useful experiment would overlap cache
request issue with execution while preserving the registered CPU boundary.
Saving one clock for every explicit access would give 12.54 MIPS at the
same instruction count. Achieving 14 MIPS requires saving about 530000
clocks, so fetch and reply overhead would also need work.

## Reproduction

Use the same guest build as 73. Set MICRO to the absolute path of
native-stack-v6.c32u and GUEST_BUILD to the absolute build directory with
cons32cc, shell.img, native-stack-v6.c32u and kernel.c32n. The kernel SHA-256
was `bd72ba7cfe6c2cc7d00b0f6f27569e4e86965f9b23f98a5f6b9c62d424aa537a`.
The tests shorten cold clear and preload guest RAM.

```sh
sh fpga/test/compact/copy.sh
sh fpga/test/compact/test.sh --profile
```

The CSC, PSX memory, isolation and CPU integration sections of
[bus.sh](../../fpga/test/compact/bus.sh) were also run. Directed checks cover
read and write faults, cache replacement, deferred reads, STOP, quiesce
and four ordered MMIO writes. Unrelated standalone graphics benches
and the full guest boot were outside this run.
