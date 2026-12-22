<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 73 · PSX SDRAM at 96 MHz and four-word COPY

Local Verilator experiment. CPU and CSC remain at 32 MHz, graphics and synth
at 64 MHz. No Quartus fit, post-route checks, pin measurements or deployment.
Build 72 is the separate three-stream control, based on 71b at
`ae83e0234bb067dab368c3d5ac1d178df39c042b`.

## Results

The same [test](../../fpga/test/compact/copy.svh) runs both machines with the same
native microcode (SHA-256
`1ecdc3cf8ebca52283c44e39172ec100699c476f2c7f30255fdf97b8f51ef87a`).
MOVEW copies 64 KiB from 0x10000 to 0x20000. Each list copies 16 KiB,
also separated by 64 KiB, from 0x30000 or 0x50000. List-only runs have a
CPU branch loop. PCM is idle in the throughput tests. The bench preloads
the test program and data and shortens cold clear. Counts exclude setup.
CPU timing spans MOVEW. DMA timing spans the first through last list commit,
including descriptor and END transactions. Two-list rates are aggregate.
Each MB/s counts decimal payload bytes once. Concurrent rows have different
measurement windows and cannot be summed.

| Timed operation | 72 clocks | 73 clocks | 72 MB/s | 73 MB/s | Speedup |
|---|---:|---:|---:|---:|---:|
| CPU alone | 170716 | 154515 | 12.28 | 13.57 | 1.10× |
| CPU with one list | 212606 | 171451 | 9.86 | 12.23 | 1.24× |
| CPU with both lists | 255736 | 188516 | 8.20 | 11.12 | 1.36× |
| One list | 78022 | 24715 | 6.72 | 21.21 | 3.16× |
| Two lists | 156123 | 49515 | 6.72 | 21.18 | 3.15× |
| One list with CPU MOVEW | 81095 | 26083 | 6.47 | 20.10 | 3.11× |
| Two lists with CPU MOVEW | 163298 | 52300 | 6.42 | 20.05 | 3.12× |

One list now takes 2056 commits instead of 8200. The 1024 reads and 1024
writes each transfer 16 bytes. The remaining eight commits fetch the
instructions and descriptor. Observed ACT commands fell from 8213 to 2054.
All destination words and adjacent sentinels matched. CPU load and store
addresses, data and the original CPU source were checked as well.

A 17-word COPY with exchanged endpoints at offset 0x7f4 crossed the chip
boundary in 227 clocks versus 437. It issued three line pairs and five
scalar pairs. Shifting only the destination by four bytes forced all 17
pairs to stay scalar and took **454 clocks versus 437**. These are word
aligned tests. The direction bit exchanges endpoints and keeps ascending traversal.
The maximum shared list grant gap was 20 clocks versus 17 in the list-only
runs and 24 versus 23 under two-list CPU load. This remains a fairness
policy without a hard 16-clock bound.

## Where time goes

The [direct PHY test](../../fpga/test/compact/psx_copy_test.sv) feeds the same 16 KiB
copy to the new command engine. It waits for each line before supplying that
line to the write input. Initialization and scoreboard reads are outside
the timed interval. The model counted 33139 pin clocks, 2048 activations,
4096 BL2 read commands, 8192 single write commands and 92 refresh commands.
All 1024 stored lines matched. This gives **47.46 MB/s** with this producer.

The integrated list takes 72.41 pin clocks per line pair versus 32.36 directly.
The difference includes CSC ownership changes, separate read and write
grants, snoop and commit, CPU execution and list overhead. The experiments
do not isolate individual costs. At 96 MHz × 16 bits, peak one-way traffic
is 192 MB/s and the ideal copy ceiling is 96 MB/s. The controller test
uses 49.4% of that copy ceiling. The list uses 22.1%. A bounded queued
line transfer at the CSC would be the next throughput experiment. Keep
CPU turns and PCM deadlines visible in the measurements.

A second run counted the CSC states in the one-list test. Each row is
a non-overlapping interval. The entry for the next read excludes the
first read. The remaining 68 clocks are list setup and termination inside
the measurement window.

| Interval | Total C clocks | Mean per line pair |
|---|---:|---:|
| Read grant through read commit | 9268 | 9.05 |
| Read commit to write grant | 5132 | 5.01 |
| Write grant through write commit and snoop | 5120 | 5.00 |
| Write commit to next read grant | 5127 | 5.01 |
| List overhead | 68 | 0.07 |
| **Total** | **24715** | **24.14** |

About 41.5% of the interval lies between grants. The CPU may make progress
here. Posted stores can also drain during this time. These numbers do not
represent removable idle time. The maximum observed wait with at least
one request pending and neither list owning a transfer was 11 clocks in
the two-list MOVEW run on both builds.

## Implementation

* [Command engine](../../fpga/memory/compact/cons32_psx96.sv) adapted from
  [PSX_MiSTer sdram.sv](https://github.com/MiSTer-devel/PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/rtl/sdram.sv).
  The GPL notice and upstream revision accompany the code. The PSX BL2
  sequencer reads four consecutive 32-bit words. The paired write loop
  issues eight single columns and auto-precharges on the last one.
  The adapter replaces the PSX-specific channels and DMA FIFO with an
  ordered physical request and one bounded line of data. Address bit 11
  still selects the chip, with bank bits 13:12.
* [Port](../../fpga/memory/compact/cons32_psx_port.sv) uses related 32 and 96 MHz clocks.
  The request and payload stay stable until acknowledged. Scalar and line
  stores are irrevocable on slot acceptance. The command engine owns all
  data before the slot is released. PCM wins after losing one available
  contest. Read cancellation drains in order. One speculative line is
  allowed after consecutive line reads and an intervening scalar RAM store.
  It stays within the 2 KiB stripe, yields to demand and PCM, and is
  invalidated by a matching store, including a masked store. This restores
  overlap lost when the first prototype waited for every full line.
* [CSC](../../fpga/processor/compact/cons32_csc.sv) banks the existing 8 KiB cache
  four ways by word position, with independent direct-mapped tags. It fills
  a whole line for RAM misses. CPU and descriptor requests still retire one
  word at a time. MMIO, boot and PCM remain scalar. List source reads bypass
  a single-word cache hit when they require all four words. CSC retains
  the upper words separately per list and snoops one aligned instruction
  line for every list RAM store.
* [DMA](../../fpga/io/cons32_single_dma.sv) requests four words only if both effective
  addresses are aligned to 16 bytes, both are in main RAM and at least four
  words remain. The two endpoints advance together on successful writes.
  A stop can take effect between grants. Partial line progress is never
  published. The [contract](../../fpga/mister/csc-io.md) adds one burst bit per sequencer
  and 193 internal MEM signals. The CPU and device interfaces are unchanged.

## Guest and regression checks

The compact bus suite passed, including the isolation audit, CPU cache and
stack tests, PCM during an 800-clock graphics stall, DSP upload, two lists
and all six opcodes, and warm restart. The scalar compatibility suite passed
with cache off and on. The pin test also exercised partial writes, an
abandoned read, read-ahead invalidation and PCM contention.

An integrated shell replay reached the kernel, mounted the 65,536-sector
disk, launched /BIN/SHELL and answered `ver` through the input FIFO.
The guest reported kernel and shell 0.1.0+2. The test ended at cycle
23,062,422 with 7,263,340 CSC hits in 7,388,120 CPU RAM reads. This used
the short clear and preloaded kernel with the real CPU and pin model.
Full-size cold clear was verified separately. The shell run stopped after
`ver`. It did not run the optional in-guest application probe.

## Timing and replay

For the [AS4C32M16SB-7 model, table 16](https://www.alliancememory.com/wp-content/uploads/AllianceMemory_512M_SDRAM_Bdie_AS4C32M16SB-7TXN-6TIN-7BIN__Rev1.4_June2024NK.pdf#page=22),
tRCD and tRP are 21 ns minimum. Two 96 MHz clocks are only 20.83 ns.
Use three clocks. The controller uses CL2, an inverted forwarded clock
and a full pin period before the input sample. A NOP selects the chip
before ACT or refresh. Both chips refresh on a nominal 700-tick schedule.
The initial directed test measured a maximum interval of 714 ticks.
The full-size pin run checked 17,170,432 bytes of cold clear, the last line
of RAM and the last ROM word. It passed 108 reads, 108 writes and 160 PCM
transactions with a maximum refresh gap of 712 ticks on both chips.
The new clock replaces the earlier 128/64 MHz schedule. The new SDC and
report paths require Quartus verification before deployment.

With the usual build assets present in each checkout, run from the 73 root
under WSL. Use the same absolute MICRO path for both runs.

```sh
export MICRO="$PWD/build/native-stack-v6.c32u"
SCALAR72=/absolute/path/to/72 sh fpga/test/compact/copy.sh
sh fpga/test/compact/copy.sh
sh fpga/test/compact/bus.sh
sh fpga/test/compact/memory.sh
verilator --binary --timing --assert -Wno-WIDTH -Wno-TIMESCALEMOD \
  --Mdir "$(pwd)/build/psx-full" --top-module psx_test -GFULL=1 \
  fpga/test/compact/psx_test.sv fpga/test/sdram_chip.sv \
  fpga/memory/cons32_ram_bus.sv fpga/memory/compact/cons32_psx*.sv
build/psx-full/Vpsx_test
```

The compact bus suite includes the 96 MHz pin test. The older scalar
memory test remains a compatibility check. It does not exercise the new
PHY. To run production cold clear and kernel download separately, use
`sh fpga/test/compact/test.sh --boot`.
