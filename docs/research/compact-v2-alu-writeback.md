<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact PP arithmetic issue and writeback

All transfers use the rising graphics clock edge at 64 MHz. Synchronous
reset drops pending operations and prevents writes. Keep all device buses
and their widths in the [board contract](../../fpga/mister/compact-ports.md).
The PP adapter owns the ordered band address queue, two result slots and
one outstanding scratch reply. The CP owns up to eight group credits,
including the registered issue and completion edges. Reconfiguration,
row updates and band export still drain earlier group operations.

The private cons32_pp port adds one input bit vector_mode from vr_pp
(176 inputs, 145 outputs). It selects the pipelined schedule during a
run of register-only groups ending with a single OUT. It stays asserted
until the last result drains. The adapter can fold OUT into the preceding
register producer when OUT reads that result directly. In this case
last_pc names the producer. Unmatched OUT reads the ordinary register
port. The CP and guest instruction format are unchanged.

The engine owns the PC, operand forwarding, lane predicates and register
file. A start with idle high transfers one group. Each arithmetic issue
reads a pair, reads operands and then evaluates on successive edges.
Forwarding handles both a just-evaluated result and an older register
write on the same edge as the operand read. Fresh groups read zero until
a register is written. The final value and byte enables remain stable
while out_valid is high and out_ready is low. Memory, DST, REMAP and
multiple-output programs retain the ordered sampler schedule.

A nonempty result sends local op 3 with the original band word index,
byte mask and packed pixels. The write commits on valid and ready.
The adapter may present the next write while a reply is pending.
Scratch keeps ready low until the last write succeeds. The next write
can transfer on that acknowledgement edge. A masked-out result
uses the same retirement order without sending a request. The adapter
captures completion before forwarding it to the CP. A failed reply
suppresses the next write, reports one terminal fault and parks until
reset. A pending opposite-bank blitter read may complete alongside a
write. The scratch unit still arbitrates conflicting simultaneous requests.

For a stream of LDX followed by OUT, the first accepted group reads LDX,
then reads operands, then produces four coordinate bytes. Later groups
can follow on consecutive clocks. Results pass through registered storage
to the RAM port. Each acknowledgement frees exactly one CP credit.
Longer sequences share the same arithmetic lanes, with one issue per
non-folded instruction. This rate assumes continuous input and ready RAM.

## 640×480 throughput

The [streaming regression](../../fpga/test/compact/pp_vector_test.sv)
checks the issue, scratch write and retirement edges on the production
buses. For both OUT and LDX followed by OUT, all 76,800 groups issued
on consecutive clocks. After pipeline fill, writes and completions also
ran on consecutive clocks. The same test exercises operand dependencies,
masks, uniform reads, short program replacement, stalls, reset and faults.

The [guest fill test](../../fpga/test/compact/pp_fill.c) uses neither
the constant clear accelerator nor texture or destination reads. Its
solid program outputs a fresh register. Its gradient outputs X. With
one OUT folded into the preceding LDX, both have one issue per group.

| Draws per band | PP busy clocks | Complete list clocks, OUT | Complete list clocks, LDX then OUT |
| ---: | ---: | ---: | ---: |
| 1 | 76,840 | 240,960 | 240,968 |
| 4 | 307,360 | 330,880 | 330,888 |
| 16 | 1,229,440 | 1,243,252 | 1,243,260 |
| 64 | 4,917,760 | 4,936,852 | 4,936,860 |

These RTL runs had no external DDR stalls. Each list exported exactly
38,400 packed 64-bit words, all checked against expected pixels. A single
draw takes 1.201 ms of PP activity at 64 MHz. The blitter is busy for
230,900 clocks (3.608 ms), overlapping part of that work. The resulting
single list takes 3.765 ms. The 16 to 64 draw difference estimates
76,950 clocks per additional screen including loop and band overhead.
The peak of 256 MPix/s applies to independent single-issue groups.

A differential RTL test matched the 49b writes across 3,552 generated
programs of 1 to 16 pairs. All 180 COPBLIT frames matched the ordered
read and write streams separately. Mean COPBLIT list time dropped from
10.31 to 5.29 ms. The texture-heavy AFTERGLOW opening changed from
41.10 to 40.81 ms. These times exclude guest setup and display refresh.

## MiSTer hardware results

Build 50e passed at the original 64 MHz graphics and 128 MHz SDRAM
clocks with Quartus 23.1std.1, standard fit, seed 7. Seeds 2 to 5
missed setup on the HDMI scaler or memory clock. Seeds 6 and 7 passed.
The [build script](../../fpga/mister/build.ps1) now selects seed 7.
The 145 board pins, 1,240 isolation report rows and 408 SDRAM pin
checks were reviewed. No setup, hold, recovery, removal or minimum
pulse width violations were reported. The worst paths entering or
leaving the PP have +1.445 ns setup and +0.149 ns hold slack.
The fitted netlist retains all eight register validity bits and a
path to the operand selector despite synthesis warning 10036.

| Fitted board | 49b | 50e |
| --- | ---: | ---: |
| ALMs required out of 41,910 | 30,227 | 30,672 |
| ALMs in final placement | 33,485 | 33,924 |
| Graphics placed ALMs including PP | 14,885.7 | 15,350.8 |
| PP placed ALMs including adapter | 4,695.9 | 5,262.4 |
| Registers | 28,438 | 28,866 |
| M10Ks out of 553 | 374 | 374 |
| DSP blocks out of 112 | 60 | 60 |
| Worst setup slack in ns | +0.149 | +0.286 |
| Worst hold slack in ns | +0.106 | +0.076 |

The board booted the same kernel, microcode and Fill.img as 49b.
Two initial runs and three more on the TV output exited successfully.
The initial runs yielded 254.692 and 254.694 MPix/s respectively for
OUT and LDX then OUT. The 50e table uses nine trials per program from
the three TV runs. The 49b baseline uses three trials per program.

| Program | 49b MPix/s | 50e MPix/s | Speedup | 50e extra draw ms | 49b single list ms | 50e single list ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| OUT | 63.982 | 254.699 | 3.98× | 1.206 | 7.069 | 3.750 |
| LDX then OUT | 36.567 | 254.690 | 6.97× | 1.206 | 8.643 | 3.750 |

All values are medians. Each trial repeats DRAW 1, 16 and 64 times
per band with one export per band. The extra draw estimate divides
the difference between 64 and 16 draws by 48 and by 16,000 ticks/ms.
The single-list timer includes export and ends at CP retirement.
Publication is checked separately. First draws were sometimes slower.
Across the three TV runs single lists ranged from 3.749 to 5.521 ms
for OUT and from 3.749 to 4.785 ms for LDX then OUT.

All 45 one-second framebuffer samples matched at every pixel, with
10 solid frames and 35 ramps. Only two patterns are displayed and the
guest deliberately holds each. These measurements cover rendering
and memory output. They do not measure the panel refresh rate.
