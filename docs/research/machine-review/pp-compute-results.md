<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Four-lane PP compute results

[ADR 0064](../../adr/0064-four-lane-pp-compute.md) uses the existing compact
machine and four ALUs. The [contract](../../../spec/graphics/pp-compute.md)
covers the C device, the FPGA and the SDK. Rebuild guest programs that
allocate [PPProgram](../../../spec/abi/libpp-v1.md). A builder now takes
2,056 bytes. The [guest test](../../../tests/graphics/compute.c) shows
how to submit a numerical job and read an unaligned subrange through
[LIBGFXCORE](../../../spec/abi/libgfxcore-pp-v1.md).

## Matched C and RTL output

The [replay](../../../fpga/test/compact/pp_replay.c) runs the Chrome and
Velvet instruction sequences from [AFTERGLOW](../../../examples/graphics/afterglow/effects.c)
over a 640 x 480 backdrop in ten 48-row bands. The five deterministic
256 x 256 textures wrap. The [DDR model](../../../fpga/test/compact/pp_replay_test.sv)
injects request and reply stalls. Each run compares all 38,400 ordered
64-bit writes with the C device. Timing runs from IRQ 9 to dispatch completion.
These are simulated shader frames with synthetic inputs. The standalone
AFTERGLOW controls test runs the guest application separately.

| Work for either group count | Chrome | Velvet |
| --- | ---: | ---: |
| Graphics clocks | 6,216,150 | 579,317 |
| Equivalent time at 64 MHz | 97.13 ms | 9.05 ms |
| Retired vector pairs | 691,200 | 153,600 |
| Accepted sample vectors | 384,000 | 76,800 |
| 128-byte DDR refills | 186,910 | 512 |
| DDR read bytes | 23,924,480 | 65,536 |
| DDR write bytes | 307,200 | 307,200 |
| Clocks without pair issue in texture mode | 5,414,484 | 315,320 |
| Register coordinate reads | 76,800 | 0 |
| Demand valid with ready low | 5,620,045 | 9,380 |

For comparison, the unmodified build 66 RTL (802c50a8) ran the same two
input traces, stall pattern and output assertions. The baseline testbench
omitted the new internal PP counters and the pair-count assertion. Chrome
took 9,238,576 clocks and 262,665 refills. Velvet took 1,911,800 clocks and
512 refills. On these traces the shared four-lane design reduces clocks by
32.7% and 69.7% respectively. Chrome also transfers 9,696,640 fewer DDR
read bytes. A second PP would need arbitration for the same memory ports.
The [earlier expansion estimate](../../../fpga/mister/compact-expansion.md#3-second-pixel-processor)
uses a different baseline. No dual-PP fit or throughput is claimed here.

The last three counters overlap. Eight and twelve groups take identical
time for each shader. Chrome spends about 90% of its clocks holding a
memory request. The next performance experiment should measure cache
locality and sampler throughput. The current sampler can look ahead one
independent pair. A dependent read waits for all earlier pairs in its group.

The third replay loads all 256 signed I4 products through VTAB, adds 300
and exports halfwords. After ENDB and FENCE a second shader reads both
bytes via TEX.REG and writes half the reconstructed value as an index.
The [shared fixture](../../../tests/components/gfx2_products.h) gives
285 and 142 for input D5 hex. The model checks every element against
integer arithmetic. The RTL checks all 96 writes in order. Eight groups took 2,550 clocks
and twelve took 2,526. Both ran 768 pairs with 256 sample vectors and
eight DDR refills. The extra groups saved 24 clocks, under 1%.

The [issue test](../../../fpga/test/compact/pp_issue_test.sv) compares
a nested sum with six unrolled additions. It also checks the 256th
iteration when ENDREP occupies PC 255, including a stalled output.

## Cache capacity and texture placement

The [shared 64 KiB input TRAM](../compact-v2-input-cache.md) has 64 sets,
two ways and four 128-byte sectors per 512-byte line. With no pinned
scratch lines, textures whose bases differ by 64 KiB map corresponding
offsets to the same set. The stagger replay inserts a 512-byte gap between
each of five textures, using an extra 2 KiB of VRAM. Texture contents and
expected pixels stay identical. Neither layout changes the guest allocator.

| Eight groups, Chrome | Gap | Refills | Graphics clocks | ms at 64 MHz |
| --- | ---: | ---: | ---: | ---: |
| Current mapping | 0 | 186,910 | 6,216,150 | 97.13 |
| Current mapping | 512 | 42,208 | 3,432,169 | 53.63 |
| 64 KiB, folded set index | 0 | 38,914 | 3,379,961 | 52.81 |
| 64 KiB, folded set index | 512 | 42,937 | 3,457,970 | 54.03 |
| 80 KiB, 80 sets | 0 | 25,700 | 3,160,235 | 49.38 |
| 80 KiB, 80 sets | 512 | 25,877 | 3,163,871 | 49.44 |

The first two rows run on the production RTL. The others are exploratory
Verilator experiments in temporary copies of the refill and bank modules.
They preserve the two ways, sector size, LRU and refill latency. For the
folded index, XOR byte address bits 14..9 with 20..15. For 80 sets use
the 512-byte line number modulo 80 and extend each of eight byte banks
from 8,192 to 10,240 rows. Both mappings apply to fill, hit and invalidation.
All output comparisons passed. At zero gap Velvet took 579,317 clocks with
512 refills in all three cases.

The larger cache also changes set selection, so the aligned comparison
combines capacity and conflict effects. Once staggered, the larger cache
saves 7.8% of Chrome time. At the current packing density it would cost
about 16 additional data M10Ks, plus any directory and indexing overhead.
Neither experimental mapping has a board fit, timing result or scratch
ownership qualification. Test representative asset layouts before spending
that memory or adding address logic to the lookup path.

## AFTERGLOW title with the shipped atlas

The [title replay](../../../fpga/test/compact/pp_replay.c) uses the guest's
[optical program](../../../examples/graphics/afterglow/optics.h) and the
generated GLOW.DAT. It draws a 576 x 112 banner over a flat 640 x 480
backdrop. With the dissolve threshold at 80, inserting 512-byte gaps
between fields changed refills from 667 to 670 and left the time at
648,281 graphics clocks. The guest retains its packed atlas.

At threshold zero every wave value passes the dissolve test. The guest
can use the letter mask directly and skip the wave sample. The table
compares the same frame with both programs on the 64 KiB configuration.

| Title at threshold zero | Vector pairs | Sample vectors | Refills | Graphics clocks |
| --- | ---: | ---: | ---: | ---: |
| Dissolve program | 145,152 | 80,640 | 667 | 648,293 |
| Solid program | 96,768 | 64,512 | 436 | 550,481 |

The solid program saves 15.1% of the clocks in this replay. The test
compares every output pixel between the two C runs and checks all
38,400 ordered writes from the solid program in RTL. This measures
a single title draw and backdrop, excluding the rest of the show.

## Selecting the group count

The board build defaults to eight groups. The additional four groups
saved less than 1% on the product test and no clocks on the two 640 x 480
replays. The [MiSTer builder](../../../fpga/mister/build.ps1) accepts
-PpGroups 12 for synthesis comparisons. Software uses the same capability,
instruction encoding, command list and SDK in either case.

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, standard
fit, seed 1, the existing clock constraints and the complete MiSTer top.
[Build 66](../../../fpga/mister/compact-66.md) supplies the board baseline.
The comparison rows measure the same RTL before shortening critical paths.
The two ALM columns describe required resources and actual placement
respectively. They are separate measures of the same logic.

| Board | ALMs needed | Placed | Registers | M10Ks | DSPs | Setup ns | Hold ns |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Build 66 | 32,073 | 35,369 | 29,695 | 458 | 62 | +0.353 | +0.098 |
| Eight, comparison | 35,008 | 37,648 | 32,901 | 472 | 65 | -1.312 | +0.115 |
| Twelve, comparison | 35,339 | 37,844 | 33,438 | 472 | 66 | -1.357 | +0.076 |

Both comparison images missed 64 MHz setup. The eight-group PP including
the adapter needed 7,457.7 ALMs and 5,792 registers. Twelve needed 7,885.3
and 6,313 respectively. Both used 26 M10Ks and 15 DSPs in this hierarchy.
Ten of those M10Ks hold the replicated lane and sample banks. Quartus
inferred 36,650 registers for the isolated twelve-group engine with the
original inline arrays. Isolating the synchronous RAM ports and sharing
one FETCH word across lanes reduced that count to 4,714 before fitting.

The longest setup path on both builds ran from the CP issue payload
into the PP arithmetic or indexed output. The revised design registers
operand ownership at read time and uses the execution stage for predicates.
Local addresses now use the existing sample register. The upload controller
calculates the last byte when the guest sets the range. The blitter registers
beat eligibility alongside the FIFO count. The changes preserve clock
constraints and do not introduce extra transactions.

## Board qualification

The default eight-group build with 64 KiB of input TRAM meets timing on
all constrained paths at all four corners. Quartus Prime Lite 23.1std.1
build 993 used standard fit and seed 1. The worst setup slack is +0.043 ns
on the 64 MHz graphics clock at slow −40 °C. The 128 MHz memory clock has
+0.100 ns. Worst hold, recovery, removal and minimum pulse width margins
are +0.075, +3.962, +0.360 and +0.781 ns respectively.

The [compact constraints](../../../fpga/mister/cons32.sdc) give the fitter
7.2 ns for two internal paths that previously had a 7.812 ns setup
requirement. The clocks, pin constraints, hold checks, controller RTL
and guest wait states are unchanged. The fit reused the original synthesis
database. Repeating TimeQuest on the same routed design with the original
constraints confirmed the improvement.

| Worst internal setup (ns) | Original fit | New fit, original limits | New fit, 7.2 ns limits |
| --- | ---: | ---: | ---: |
| Cold reset to address | -0.108 | +1.197 | +0.585 |
| Captured DQ to read registers | -0.047 | +0.712 | +0.100 |

The fit passed the 145 physical pin checks with zero virtual pins, device
isolation and all 408 external SDRAM checks. The worst external read
setup is +1.532 ns. No PP base or slot register reaches the 1,088 TRAM
data and write-enable registers. All clocks are constrained. As in
build 66, four input and 50 output ports on the wrapper are unconstrained.
The assembler generated the PP64 RBF used for the physical tests below.

The default fit leaves 81 of 553 M10Ks and 47 of 112 DSPs free. Relative
to build 66 it needs 2,691 additional ALMs, 14 additional M10Ks and
three additional DSPs. The PP and adapter need 7,206.4 ALMs, 5,753
registers, 26 M10Ks and 15 DSPs. The engine accounts for 4,424 registers
and 21 M10Ks within those totals.

### Placement comparison

Only the first row uses the tighter SDRAM limits. The original seed 1
fit met the graphics clock by 0.038 ns and failed four memory endpoints.
Seed 3 stopped inside the fitter before placement.

| Placement seed | ALMs needed | Placed | Registers | M10Ks | DSPs | Setup ns | Hold ns |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1, default | 34,764 | 37,469 | 33,026 | 472 | 65 | +0.043 | +0.075 |
| 1, original | 34,868 | 37,467 | 33,105 | 472 | 65 | -0.108 | +0.097 |
| 2 | 34,820 | 37,552 | 33,023 | 472 | 66 | -0.068 | +0.082 |
| 4 | 34,759 | 37,544 | 32,998 | 472 | 66 | -0.104 | +0.078 |
| 5 | 34,750 | 37,473 | 33,027 | 472 | 66 | -0.090 | +0.080 |
| 6 | 34,807 | 37,442 | 32,934 | 472 | 66 | -0.080 | +0.079 |
| 8 | 34,726 | 37,466 | 32,965 | 472 | 65 | -0.264 | +0.052 |

### Why the original seed 1 fit missed SDRAM setup

At the slow 100 °C corner, the 16 MHz cold-reset register drives 96
loads. It must reach the address registers on the next 128 MHz edge.
The route to A7 uses 7.145 ns of interconnect in an 8.088 ns data path.
A7 and A8 miss by 0.108 ns and 0.103 ns respectively. On the return
path, DQ11 has already been captured at the pin. Its routes to `low_half[11]`
and `reply[27]` have no combinational logic, about 5.4 ns of interconnect
and 0.047 ns of negative slack each. Clock skew between the I/O and
fabric registers reduces the available time.

The [SDRAM report](../../../fpga/mister/report-sdram.tcl) now checks
these groups separately from the external pins. The table gives the
smallest setup slack over all four corners. Seeds 2, 4, 5 and 8 meet both
internal checks but miss setup in graphics. Seed 6 misses setup on
captured data and in the graphics upload path.

| Seed | Cold reset to address (ns) | Captured DQ to read registers (ns) |
| --- | ---: | ---: |
| 1 | -0.108 | -0.047 |
| 2 | +0.275 | +0.255 |
| 4 | +1.019 | +0.467 |
| 5 | +0.374 | +0.579 |
| 6 | +0.642 | -0.058 |
| 8 | +0.888 | +0.592 |

## Physical board verification

On 16 December 2026 the DE10-Nano booted the PP64 RBF with the native
v6 microcode, kernel and PPCHECK shell disk. The launcher used a separate
directory from build 66. All five files matched their SHA-256 checksums
on the board before boot. The [guest commands](../../../fpga/mister/README.md#pp64-reference)
ran in one session.

- PPCHECK returned exit 0 twice before the demos and again after both
  demos. The program checks values in guest memory, including a prepared
  256-pair program, two nested loops and unaligned numerical readback.
- AFTERGLOW ran to natural completion and returned exit 0. Captures of
  the two graphics buffers showed the title, tunnel, plasma, ocean and
  closing credits. The board test did not measure the analog audio output.
- RAILBALL ran a demo match and returned exit 0 after Q. The
  [build 66 method](../../../fpga/mister/compact-66.md#from-the-railball-hang-to-the-board-test)
  sampled 14 rows in each framebuffer for 32 seconds. Grouping changes
  on the same bank within 13 ms and excluding consecutive duplicate
  samples gave 394 changes over 13.017 seconds of active countdown,
  about 30 per second. This estimate covers 13 one-second decrements
  spaced 0.9 to 1.1 seconds apart. It excludes goal pauses and restarts.

| Tested file | SHA-256 |
| --- | --- |
| CONS32_PP64.rbf | d76de445e6520b943c25fd6b1d344801b5b337b888da0d970312204534850df9 |
| Shell.img before boot | 9c5fea4982848ea7085d27021f5995c13f91ecb917bb94efa28c6cbef3ddc234 |
| Kernel.c3n | 44e18dd10f84fad36c29bbe396ee4e41e699d11a45a131eceecf32aab1af5e53 |
| Native.uco | ea3838ccef52f8ee296ba9fc97d721bdb351e054e78748d6b00598d1d93be1a6 |

## Reproduction

From the repository root with the project toolchain and Verilator, run
the following checks. The replay builds both context counts.

~~~sh
make CC=clang test test-gfxcore test-afterglow
make CC=clang test-pp-replay
sh fpga/test/compact/bus.sh
sh fpga/test/compact/memory.sh
~~~

The graphics test builds a separate shell image with the production
graphics driver linked into PPCHECK. To reproduce it, run
`make CC=clang build/ppcheck.img` and boot that image on a matching
compact machine. Run `run ppcheck compute` at the guest prompt and
check for `exit 0`. The test exercises nested loops, a prepared
256-pair program, alias rejection and readback across padded rows.

For the board, run the [MiSTer builder](../../../fpga/mister/build.ps1)
with -CompactV2, a pinned template and a fresh build directory. Keep
the defaults for group count, fit effort and placement seed. Check
output_files/CONS32.sta.summary for all clocks and output_files/sdram-paths.rpt
for the worst internal and external SDRAM paths. To compare a routed
design with the earlier budget, copy the fitted project to a separate
directory, remove only the two 7.2 ns limits there and rerun TimeQuest
without refitting. The pin constraints must stay in place.

The [compute simulation](../../../fpga/test/compact/pp_compute_test.sv)
times the transfer from writing the result token through popping the last
word. The 20,478-byte subrange took 82,528 clocks both with and without
concurrent 640 x 480 scanout, equivalent to 15.88 MB/s at 64 MHz.
This includes a deliberate 600-clock initial stall and assumes a simulated
MMIO consumer. Guest polling and scheduling can lower throughput. The test compares
every byte, skips row padding and verifies the partial last word. It also
checks a stale token, an overrun, FIFO backpressure and release with an
outstanding refill. The [context test](../../../fpga/test/compact/pp_context_test.sv)
injects a fault into the third group. Two older results finish and the
failed and younger groups produce no writes.

Sustained download bandwidth on physical DDR remains unmeasured.
The C device estimates service time. Its command
delays do not predict the measured RTL cycle counts.
