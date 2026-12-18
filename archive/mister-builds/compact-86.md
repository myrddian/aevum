# Build 86 SDRAM read alignment

The [85d hardware test](compact-85d.md#physical-boot-test) read
`2101 … 2107 2107` from a line that should have started with `2100`.
A clean timing report alone did not establish the correct burst position.

## Cold start

The [PHY](../../fpga/memory/compact/cons32_psx96.sv) clocks the 16 input registers
continuously at 96 MHz. Before handing the port to the RAM clear, it
writes `963c 69c3` at row, bank and column zero on each chip and reads
the pair back. The normal first assembly slot sees `963c` for a tick 4
capture or `69c3` for a tick 3 capture. Each chip retains its own selection.
The selector advances the assembly and completion strobes together for
both scalar reads and four consecutive BL2 reads. No extra cycle is added
to normal reads. The port receives no probe completions.

The cold clear overwrites the markers at byte addresses 0 and 2048.
CPU warm reset does not retrain the PHY. The forwarded clock, CAS
latency, I/O sampling edge, refresh policy and SDC limits are unchanged.
This corrects a whole-beat displacement. It cannot resolve individual
bit skew or a transition inside the input register's setup/hold window.
Only an exact upper marker selects early capture. Other samples keep the
original ordering.

## Reproduction

Run `sh fpga/test/compact/phy-delay.sh` with Verilator. The pin model
sweeps a constant delay per chip from 2.50 through 14.25 ns in 0.01 ns
steps. The 2.50–7.50 ns interval covers the SDC input range. Longer
delays exercise the earlier build 82 model limit. There are four extra
points bracketing the ideal 3.906333 ns transition plus the two opposite
combinations of 2.50 and 7.50 ns. These are simulated response delays.
They do not measure the physical board or model jitter.

All 1,182 cases passed. Each checks the numbered line, both cleared
markers, isolated startup traffic, masked stores, 160 PCM operations,
refresh spacing and 1,024 dependent line copies. The direct 16 KiB
copy took 33,137 clocks when both chips returned early and 34,332
when both used the original slot. This includes refresh and excludes
cold start.

A separate split CPU, eight-group PP simulation used production clears,
the native loader, the rebuilt 85d C32N7 kernel, C32U4 MMU microcode
and shell disk. Chip delays were 2.50 and 7.50 ns. The loader transferred
210,876 bytes. The guest mounted the disk and answered `ver` through
the input FIFO at 15,728,441 guest clocks including the test's final wait.

## Seed 4 fit and board verification

Quartus Prime Lite 23.1std.1 Build 993 ran a standard fit for
5CSEBA6U23I7 with one synthesis worker and four fitter workers.
Use `-CompactV2 -SplitNative -PpGroups 8 -PlacementSeed 4` with
[build.ps1](../../fpga/mister/build.ps1). The compact bus regression passed 138 checks.

| Whole machine | ALMs needed | ALMs occupied | Registers | M10Ks | DSPs |
|---|---:|---:|---:|---:|---:|
| 85d seed 4 | 40,656 | 40,891 | 37,361 | 501 | 70 |
| 86 seed 4 | 41,076 | 40,944 | 37,213 | 501 | 70 |

Quartus estimates 834 ALMs of headroom. Final placement leaves 966 empty.
The difference between builds includes changes in packing and routing.

| Worst slack in ns | Setup | Hold |
|---|---:|---:|
| CPU and CSC, 32 MHz | +0.551 | +0.112 |
| Graphics and audio, 64 MHz | +0.208 | +0.059 |
| SDRAM, 96 MHz | +0.031 | +0.106 |

All four corners passed with zero failing endpoints for setup, hold,
recovery and removal. All 145 board pins and 128 SDRAM edge relationships
passed. The tightest SDRAM read paths were DQ[9] setup and DQ[2] hold.
The separate isolation audit still fails on the four pairs from 85d.
Sequencer lists reach the native loader, ROM loader and RAM. The private
CPU reaches interrupts. Those 32 audit rows caused the build wrapper
to exit nonzero after the timing checks.

The MiSTer verified all seven bundle files by SHA-256. The shell booted
twice using the rebuilt 85d software and answered `ver` on the first boot.
Between boots the same eviction diagnostics used on 85d returned
`2100 2101 2102 2103 2104 2105 2106 2107` and
`2108 2109 210a 210b 210c 210d 210e 210f` in both framebuffers.
The default GUI disk was installed but not tested in this run.

RBF SHA-256 is
`1329426747e7bc6ed93d063a0d52f5bc2cbe70a64e30b7ff0446883ad9fea099`.

## Physical demo checks

The normal shell ran `run copblit`, `run copblit2` and `run afterglow`
in sequence. The first two demos animated and exited on Q. AFTERGLOW
played through the closing credits. Both framebuffer checksums changed
between ten-second samples during the show. All three programs returned
`exit 0`. Sampling verifies scene progression, without measuring FPS or
audible output.

The repository-wide `make test` stopped at `check-structure`. The same
check on parent `b27919a` reported the same 42 violations and 58 warnings.
The existing PHY sequential block grew from 187 to 208 lines against the
100-line limit. The simulation and hardware results above apply to this
exact implementation.
