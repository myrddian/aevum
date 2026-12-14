<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact board SDRAM comparison

These runs use the same 16 MHz CPU, 128 MHz memory clock, 64 MHz graphics
clock and single pixel processor. [38c](compact-fit.md) used a final
halfword bypass. 39a registers the request, both data beats, response
and pin outputs. 39b adds the [shared RAM cache](../../docs/adr/0051-compact-sdram.md).
The cache contains 2,048 entries. Each entry has 32 data bits, an
11-bit tag and a valid bit. Stores go through to SDRAM. There are no
dirty lines to drain before DMA. This profile uses 16 MiB of main RAM.

## Placement

Quartus Prime Lite 23.1std.1 build 993, 5CSEBA6U23I7, physical
`sys_top`, fast fit, MiSTer framebuffer enabled. The cached board has
9,977 unoccupied ALMs, 179 spare M10Ks and 52 spare DSPs.

| Fitted metric | 38c | 39a | 39b |
|---|---:|---:|---:|
| Occupied board ALMs | 31,972 | 31,726 | 31,933 |
| Estimated ALMs needed | 28,758 | 28,552 | 28,675 |
| Board registers | 26,645 | 26,846 | 26,822 |
| M10K | 365 | 365 | 374 |
| DSP | 60 | 60 | 60 |
| SDRAM hierarchy occupied ALMs | 284.2 | 281.2 | 340.6 |
| SDRAM hierarchy registers | 211 | 308 | 358 |
| SDRAM hierarchy M10K | 0 | 0 | 9 |

The cache accounts for all nine added M10Ks (90,112 bits). The hierarchy
grew by 59.4 placed ALMs and 50 registers. Other placement and register
duplication changes contribute to the whole-board difference of 207 ALMs.
At synthesis the controller used 307 combinational ALUTs and 329 registers
without cache, 419 and 373 with it. ALUTs are a different unit from ALMs.

## Timing

Both fits produced RBFs and verified 145 assigned pins and zero virtual
pins. Both failed TimeQuest. The supplemental check counted 408 external
checks over four models, with 250 failures on 38c and 32 on each buffered
build. All 32 are read setup failures, 16 bits at each slow corner.
The old interface forwarded the clock directly. The buffered controller
inverts it, preselects the chip during NOP and captures each read beat
1.5 periods after launch. The SDC reflects those changed edges and the
chip's 2.5 ns minimum data hold. Slack includes the changed timing model.

| Worst slack (ns) | 38c | 39a | 39b |
|---|---:|---:|---:|
| SDRAM read setup | −32.576 | −1.554 | −1.554 |
| SDRAM read hold | +1.162 | +0.281 | +0.281 |
| SDRAM write setup | −20.950 | +0.125 | +0.118 |
| SDRAM write hold | −0.711 | +1.642 | +1.642 |
| SDRAM command setup | −27.426 | +0.352 | +0.341 |
| SDRAM command hold | −1.101 | +1.480 | +1.479 |
| Board setup | −32.576 | −28.767 | −28.489 |
| Board hold | −6.755 | −4.591 | −5.939 |

On 39b the worst SDRAM read ends at `dq_in[4]`. Its 0.281 ns worst
hold margin leaves little scope to shift capture later. The worst board
setup path runs from the SDRAM initialization state through `base_reset`
to CPU bus `data[5]`. The worst hold path crosses from `vid_de_h[14]`
to `dout[14]` in the host video measurement logic. Internal paths from
DMA to graphics and from bus ownership to the SDRAM address register
also fail. No physical boot has been verified.

## Guest measurements in RTL

The runs used the same kernel 0.1.0+95, microcode and shell disk.
One wait means the first response edge stalls and the next completes.
Guest cycles count from CPU release. They exclude power-up, initial
memory clearing and the loader. Ranges reflect the uncached test's
progress reporting interval of 1,000,033 cycles.

| Measurement | 39a buffered | 39b buffered with 8 KiB cache |
|---|---:|---:|
| Full cold boot to `ver`, unmodified disk | 27–28 M cycles | 17–18 M cycles |
| Smoke test through `ver` | 26–27 M cycles | 17,638,975 cycles |
| Smoke test through `/BIN/PROBE` | 54–55 M cycles | 36,601,455 cycles |

The smoke test preloads RAM, shortens clears and adds the probe to a
temporary disk. Its counters include successful main RAM reads by
both masters and exclude ROM, MMIO and PCM. One-wait completions
also include reads that can reuse an already pending response.

| Cumulative through | Reads | Cache hits | Hit rate | One-wait reads |
|---|---:|---:|---:|---:|
| `ver` | 5,912,961 | 5,668,129 | 95.86% | 5,668,626 |
| Probe | 11,567,381 | 10,921,667 | 94.42% | 10,923,308 |

## Wait distribution

The [memory test](../test/compact/memory.sh) runs both variants. It
compares each completed word with the C model. Its 32 KiB sweeps,
random byte masks and alternating same-bank traffic deliberately
exercise misses. It does not model the boot workload.

| Wait edges | 39a reads | 39b reads | 39a writes | 39b writes |
|---:|---:|---:|---:|---:|
| 1 | 0 | 509 | 5,091 | 5,089 |
| 2 | 0 | 0 | 43 | 45 |
| 3 | 17,925 | 17,532 | 0 | 0 |
| 4 | 3,451 | 3,190 | 0 | 0 |
| 5 | 142 | 287 | 0 | 0 |

Neither run guarantees two waits. A miss still crosses the ordered
request and reply registers. Refresh and a previous transfer can delay
it further. The cache reduces the frequency of misses on repeated
reads. It does not shorten a miss.

## Reproduction

Follow the [compact instructions](README.md#compact-v2). For the uncached
case set the compact `cons32_sdram` parameter `CACHE` to 0 before staging.
39a was synthesized before the cache logic was added. The regression
uses the disabled parameter to repeat its transaction checks.
The full cold boot uses the chip timing model and the native file
handshake. The disk, scaler, DDR service and input are simulated.
