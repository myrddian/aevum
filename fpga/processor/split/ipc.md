<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 75 CPU simulation

[Fixed-work results](fixed.md) · [Integrated design](integration.md) · [Standalone unit tests](results.md) ·
[Board driver](../../test/compact/test.sh) · [Instruction fetch profile](fetch.md)

See the [updated instruction cache and graphics wait measurements](fetch.md)
for the subsequent comparison on the same playback window.

## Caller-save compiler and write-back cache

The 32 MHz split CPU ran a freshly built kernel and normal AFTERGLOW
session with its own system image. The executable read back from the
disk matched the new build. The quick test shortens power-on memory
clears. Both CPU caches start cold. The earlier cached run below used
the previous compiler and a write-through data cache. Code, instruction
counts and polling all change, so these IPC ratios measure throughput
within equal time windows. They cannot isolate a compiler speedup or
predict how many distinct pictures the graphics engine produced.

| Interval or counter | Earlier cached build | Caller-save and write-back |
|---|---:|---:|
| First enabled framebuffer, CPU clocks | 81,012,016 | 75,678,681 |
| Native IPC, flips 2–14 including setup | 0.1972 | 0.2362 |
| Active IPC, flips 2–14 | 0.2035 | 0.2464 |
| Playback, flips 9–14 | 83.33 ms | 83.33 ms |
| Native admissions in playback | 729,928 | 941,648 |
| Playback IPC | 0.2737 | 0.3531 |
| Fetch wait clocks | 752,921 | 1,015,450 |
| Data wait clocks | 315,498 | 235,555 |
| SDRAM read bytes | 682,316 | 519,916 |
| SDRAM write bytes | 507,168 | 18,376 |
| Combined SDRAM MB/s | 14.274 | 6.460 |
| Graphics DDR3 request MB/s | 110.701 | 110.701 |
| Delayed PCM reads out of 3,675 | 888 | 302 |
| Missed audio scans | 0 | 0 |

In those five playback intervals the new code sustained 11.30 million
native admissions per second. Instruction fetch waits accounted for
38.1% of CPU clocks and data waits for 8.8%. CPU stores completed locally
110,133 times and evicted 923 dirty words. Only 12,591 data wait clocks
had an outstanding I/O address. Both runs had a single PCM voice.
See [fixed-work results](fixed.md) for the C and assembly controls.

A second run matched all 576 logged samples of CPU, sound, memory and
flip counters through flip 14, then continued to flip 38. In the next
400 ms the CPU admitted 4,531,548 instructions at 0.3540 IPC, with 38.0%
of clocks waiting for fetch and 8.9% waiting for data. The cache handled
524,666 local stores with 2,692 dirty evictions. SDRAM averaged 6.47 MB/s.
All 17,640 audio scans completed and the guest refilled 5,120 PCM bytes.

The graphics engine published 24 lists in these 24 intervals, with zero
refusals. The picture changed on 19 intervals. The [opening effect](../../../examples/graphics/afterglow/effects.c)
opens the shutter for 18 ticks, then uses integer offsets t/5 and t/9
for its star field. Repeated pictures are consistent with that motion.
The 47.5 changes per second in this sample measure visible changes only.
This short opening does not establish performance across all nine scenes.

To include picture hashes and command processor publication counts,
set `PLAYBACK=1` with the existing `--contention` command below. The test
then runs to flip 38 and saves `AFTERGLOW.ppm` in `IPC_OUT`. Hashes cover
the RGB words from the simulated scaler-selected framebuffer. The reporter
counts differences from the preceding buffer, including palette changes.
Publication counts measure completed lists. The graphics memory partner
models stalls but does not predict physical DDR3 latency.

## Full-board results

| Workload | 74 IPC | 75 IPC | 74 active IPC | 75 active IPC | Active gain |
|---|---:|---:|---:|---:|---:|
| GUI input and drag | 0.2642 | 0.2644 | 0.2720 | 0.3095 | 13.8% |
| AFTERGLOW | 0.1629 | 0.1718 | 0.1698 | 0.1833 | 7.9% |
| COPBLIT2 | 0.3713 | 0.3799 | 0.3767 | 0.3968 | 5.3% |
| RAILBALL | 0.2003 | 0.2045 | 0.2003 | 0.2045 | 2.1% |

| Workload | Interval CPU clocks | 74 native | 75 native | 74 sleep | 75 sleep |
|---|---:|---:|---:|---:|---:|
| GUI | 17,000,001 | 4,491,448 | 4,495,400 | 486,486 | 2,477,394 |
| AFTERGLOW | 6,400,002 | 1,042,807 | 1,099,736 | 258,494 | 398,923 |
| COPBLIT2 | 6,400,002 | 2,376,271 | 2,431,177 | 91,495 | 272,474 |
| RAILBALL | 6,400,002 | 1,282,234 | 1,308,650 | 0 | 0 |

The drag sent the same 13 events to both boards. Both produced 32 buffer
changes during the input window. The input FIFO and framebuffer counters
do not verify the final window position. Build 75 spent an additional
1,990,908 clocks asleep. Active IPC also includes polling. RAILBALL
executed just three accelerated divides during this opening interval.
These wall-clock measurements include all system software. For a fixed
instruction count and no external input see the [CPU runs](fixed.md).

## Matched guest instruction windows

Both RTL builds execute the same uninterrupted native instructions starting
from the same RAM and register snapshot. Capture uses the private-register
emulator during a window drag and three active demos. Timing comes from
Verilator with the compact CPU, its control store and native decoder, CSC,
physical cache, 96 MHz memory controller and pin-level SDRAM model.
The guest starts with cold fetch, predictor and CSC state. Instructions are
fetched and executed by the RTL. The recorded sequence is only an oracle.

| Guest sample | Initial PC | Instructions | 74 clocks | 75 clocks | 74 IPC | 75 IPC | Change |
|---|---:|---:|---:|---:|---:|---:|---:|
| GUI drag | 060e48 | 32768 | 95678 | 91728 | 0.3425 | 0.3572 | +4.3% |
| AFTERGLOW | 049de6 | 32768 | 85175 | 77815 | 0.3847 | 0.4211 | +9.5% |
| COPBLIT2 | 0235c4 | 32768 | 97281 | 91713 | 0.3368 | 0.3573 | +6.1% |
| RAILBALL | 0b35f0 | 13376 | 39150 | 35345 | 0.3417 | 0.3784 | +10.8% |

The four samples contain 111,680 instructions. Both builds matched every
PC and opcode. The checker also compares live depth, TOS, NOS, DSP and RSP
at admissions without pending older results. Build 75 compared 108,048
such boundaries. The checker skips those register comparisons when the
reference has already applied an outstanding result. An initial AFTERGLOW
sample crossed a guest clock read and diverged on both builds at instruction
416. The final snapshots use uninterrupted stretches of application code
without timer inputs or MMIO. These isolated windows cannot measure game
speed. Only RAILBALL executed divisions here (nine). The other three
improvements therefore come from changes outside division.

The baseline guest uses the original 74 profiling kernel and native
stack-v6 image (SHA-256 prefix 1ecdc3cf). The current source also shortens
STL and LEAL. Repeating the same comparisons with that reassembled
microcode (4c349d86) gives the following numbers.

| Sample | 74 clocks | 75 clocks | 74 IPC | 75 IPC |
|---|---:|---:|---:|---:|
| GUI drag | 93693 | 89744 | 0.3497 | 0.3651 |
| AFTERGLOW | 83611 | 76250 | 0.3919 | 0.4297 |
| COPBLIT2 | 95927 | 90361 | 0.3416 | 0.3626 |
| RAILBALL | 38484 | 34650 | 0.3476 | 0.3860 |

All eight simulations reported their expected END counters and Verilator
finish. The temporary launcher for 74 encountered a shell parse error
after the jobs ended because the launch script changed during the run.
The counter comparison checked each log individually, including the
complete GUI input sequence and the number of displayed buffers.
The repository runner now uses one script for both versions and tests
each child process exit status.

## Full-board method

Use the same kernel (bd72ba7c), microcode and per-session 32 MiB
images on both runs. Each disk has a different /SYS/BOOT.CFG. The board
bench seeds the kernel directly into SDRAM and shortens memory clears
exactly as the compact profiling regression does. Device transactions,
microcode fetch, CPU waits, DMA contention, interrupt handling, refresh
and framebuffer output run in RTL. The DDR3 pin partner is the existing
compact test memory model. This is a simulated board, with no Quartus
fit, post-route frequency result or physical MiSTer test.

Set BASELINE to the reference checkout, GUEST_BUILD to the matched
guest build, IPC_DISKS to the directory of gui.img, AFTERGLOW.img,
COPBLIT2.img and RAILBALL.img, and IPC_OUT to an empty log directory.
Both checkouts need build/font8x16.bin. From the candidate tree run

```sh
sh fpga/test/compact/test.sh --ipc74
sh fpga/test/compact/test.sh --ipc
python3 fpga/test/compact/ipc.py "$IPC_OUT"
```

The scaler can rescan the same source raster at each vblank. Its buffer
changes establish a common timing interval. They cannot establish a
count of distinct application frames.

The observer counts native admissions per unparked CPU clock, including
fetch, memory stalls and sleep. Active IPC removes only IRQ_WAIT. Endpoint
counts can differ from retirement by in-flight work. Measure the demos
from displayed buffer change 2 through 14. The GUI sequence starts with
a pointer move to (220,65), presses the left button, sends ten moves and
releases at (260,95). Each event is one million CPU clocks apart. The
observation ends five million clocks after release. The first event
waits for a displayed desktop and IRQ sleep. The guest input grid is
640 by 480 even at the 1024 by 768 desktop resolution.

## AFTERGLOW contention with the CPU caches

The split-profile simulation used the register ABI image, 2 KiB instruction
and data caches, the normal AFTERGLOW session and the RTL SDRAM partner.
Use the matched kernel, microcode and session image directories above.
Only AFTERGLOW.img is required for this test.

```sh
sh fpga/test/compact/test.sh --contention
python3 -B fpga/test/compact/contention.py "$IPC_OUT/AFTERGLOW-contention.log"
```

The session loaded a 64 KiB sample ring between displayed buffer changes
8 and 9. Measuring from 2 through 14 includes that upload. For playback,
the reporter selects the first displayed buffer change with PCM reads
and active voice samples. In this run changes 9 through 14 spanned
2,666,668 CPU clocks (83.33 ms). One voice played, with 3,675 voice
samples, 3,675 completed scans and changing stereo output. No refill fell
inside this short interval. The guest sequencer made no observed SDRAM
transfers. The pin counts include the CPU and its prefetch traffic.

| Playback path | Bytes read | Bytes written | MB/s |
|---|---:|---:|---:|
| CPU demand and prefetch | 667,616 | 507,168 | 14.097 |
| PCM | 14,700 | 0 | 0.176 |
| Combined SDRAM pins | 682,316 | 507,168 | 14.274 |
| Graphics on separate simulated DDR3 port | 1,545,088 | 7,680,000 | 110.701 |

The SDRAM data beats used 7.43% of the raw 192 MB/s peak. Commands,
row delays and refresh also consume controller time. Graphics counts
measure requests to the test DDR3 partner, excluding external display
scanout. The CPU executed 729,928 native admissions (0.274 IPC) with
752,921 fetch-wait clocks and 315,498 data-wait clocks.

Of 3,675 playback reads, 888 waited for acceptance. Queue delay averaged
1.74 memory clocks including immediate grants. The mean from first valid
to reply was 11.74 memory clocks (122 ns at 96 MHz). Both PCM and a guest
request needing SDRAM were pending for 112 memory clocks. On those
clocks the controller accepted 66 guest requests and one PCM request.
The remaining clocks had no grant. CPU requests can also arrive after
PCM service has started. The guest queue overlapped PCM service for
8,661 memory clocks, about 0.11% of the interval. This overlap counter
includes controller turnaround and can include refresh after PCM. It
does not measure CPU stall time saved by disabling sound.

The longest observed PCM wait was 25 memory clocks, and request to
reply peaked at 35 (365 ns). Peak counters cover changes 2 through 14.
The mixer averaged 52.54 CPU clocks during playback and used at most 61
over the full window against a 725 or 726 clock sample period. There
were zero missed deadlines. This short single-voice window does not
measure twelve active voices, sustained DMA, subsequent ring refills or
physical board timing.
