# PP64 compute and readback measurements

Measured on the DE10-Nano running the PP64 reference and native 16 MHz
guest on 16 December 2026. The FPGA image is unchanged. Rebuild with
~~~sh
make test-gfxcore
~~~
and run the following from the shell on build/ppcheck.img.
~~~text
run ppcheck io
run ppcheck compute
~~~

## Results

The [test](../../../tests/graphics/io.c) writes 12 rows of 130 visible
bytes at pitch 132, then reads across row boundaries from offset three.
It verifies every byte and the untouched surrounding buffer. It checks
both DMA banks and sizes from 4 through 1,540 bytes. The timings below
are individual measurements. They include the complete finish call
after a successful poll. They exclude the earlier launch and compute
intervals.

| 512-byte finish | MiSTer | Simulator |
| --- | ---: | ---: |
| CPU FIFO bursts | 1,125 µs | 1,044 µs |
| DMA, first destination plan | 2,684 µs | 2,861 µs |
| DMA, cached plan | 2,220 µs | 2,270 µs |

The default remains CPU readback. The [compact DMA engine](../../../spec/devices/mister-compact-v2.md#dma)
increments both addresses. Copying 128 words from one FIFO requires
128 one-word descriptors. Each word needs two command reads, four
descriptor reads, the FIFO pop and the RAM write. The transfer takes
eight list launches to cover the 16-word FIFO safely. Reusing descriptors
saves setup time but leaves that bus traffic. A fixed-source transfer
with backpressure would remove much of it.

On MiSTer, the CPU filled an independent array in 266 µs after launch
and still observed 23 pending polls before completion. This demonstrates
overlap. It does not establish a general speedup for asynchronous use.

Replaying an identical compute job wrote zero list or descriptor words.
For 128 blits, a shorter compute job, then the same 128 blits, the first
frame wrote 2,064 descriptor words and 129 list words. Restoring the
second frame took 32 descriptor words and 9 list words. These counts
measure CPU writes into the working bank. They exclude rendering cost.

The continuous GRAVITAS animation already uses a mixed frame with no
particle download. These numbers apply to applications using the separate
job port and do not predict a change in animation frame rate.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
