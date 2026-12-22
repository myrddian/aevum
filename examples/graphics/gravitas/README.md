# GRAVITAS

Start with two counterposed star clusters in **Collision**. The cyan and
amber colours track the original clusters as they merge. In the other
scenes, faster stars turn amber and grow longer tails. Three triangle
voices follow the scene and simulation tick. In CPU mode the measured
kinetic energy sets the upper voice.

## Running it

Type `run gravitas` in the standard V2 shell or the desktop's floating shell.
Use `run gravitas bench` for the benchmark and `help demos` for the demo list.
GRAVITAS requires PP64 compute and readback, available on the default V2 simulator.

Run `make demo-gravitas` to boot directly into the simulator demo or
`make test-gravitas` for the native guest tests. The separate `build/gravitas.img`
also includes `/BIN/PPCHECK`.

For the MiSTer bundle copy the contents of `sd` to the SD card root,
keeping your existing CONS32_PP64.rbf if its hash matches. Select
**CONS32-GravitasVR** for autoboot. The kernel restarts the session on exit.
Select **CONS32-GravitasVR-Shell** to return to the shell after quitting.

| Key | Action |
| --- | --- |
| 1 | Genesis, a cold cloud collapsing under its own gravity |
| 2 | Accretion, an orbiting disc around a heavy central mass |
| 3 | Collision, two clusters of 64 stars |
| 4 | Singularity, move the attractor with the mouse or arrow keys |
| 5 | Chaos, three moving heavy masses |
| Space | Pause or resume |
| R | Restart the current scene and resume |
| B or F1 | Toggle telemetry |
| C | Switch between scalar CPU and PP forces and show telemetry |
| M | Mute or resume music |
| Q or Esc | Exit |

## Resident simulation

On scene start the guest uploads 1 KiB of initial state. Each VRAM bank
has one 128-word row per axis. Bits 17..0 hold unsigned Q8 position and
bits 31..18 hold signed Q8 velocity. The two banks alternate. One mixed
frame records the following operations.

1. Project positions to two 128-byte rows laid end to end in five-pixel bins.
2. Evaluate all 128 sources for each target, including the zero self term.
   Read a 256 by 256 softened force map in both orientations, remove the
   bias, and write two signed 16-bit sums per target.
3. Read the old state and force, apply the external masses, kick, drift
   and bounce off damped walls. Write the opposite state bank.
4. Project the new state to three-pixel bins and load the resulting 256
   bytes directly into a REMAP table. Each 12-pixel cell selects its
   nearest star, choosing a colour, sub-tile offset, direction and trail.
   Sample the resulting 16-bit tile map and blend one layer over the sky.
   Dense groups can hide neighbours. All 128 bodies still contribute
   gravity regardless of their visibility.

The CPU handles input, sound, command recording and up to three external
masses. In Chaos the heavy masses influence one another and the stars.
The stars exert no force on those masses. The physics uses fixed-point
rounding, softened gravity and bounded velocities.

Each numerical pass ends with ENDB and FENCE. Views of the same VRAM
allocation feed subsequent passes. No per-frame particle upload or
readback is required in PP mode. Selecting CPU mode takes a one-off
snapshot and uploads the scalar state each step. Returning to the PP
continues directly from the current bank.

LIBPP's pp_load_le helper assembles 16- or 32-bit little-endian values
using four or ten instruction pairs. The existing 8 bpp sampler can
therefore read both widths on the fitted core. Run `run /demo/gravitas wide`
to try native TEX16 for projection, TEX32 for state and TEX16S for force.
The guest checks PP capability bit 4 and prints a confirmation when enabled.
Without that capability it runs the byte baseline. The ordinary demo and
`bench` keep using byte assembly because the serial gather lost throughput
in the [RTL comparison](../../../archive/research/machine-review/pp-evolution.md).
Both paths keep the repeated gravity loop on single-byte samples.

## Reading the counters

B shows the frame rate, thousands of ordered pair evaluations per second,
guest time preparing the frame (including scalar physics when enabled),
submission time, wait for publication, total frame time and tick number.
Times are in microseconds. Frame time includes input and music. Wait
includes the display interval. While paused the display keeps refreshing,
the tick stops and the pair rate falls to zero.

Bench mode compares three consecutive force and state steps per scene
against the CPU. It times five rendered PP frames without readbacks, then
checks their final state against five independent CPU steps. The reported
frame time is the mean of those five rendered frames. CPU is the last
scalar force plus integration sample. PP is the sum of the two diagnostic
job latencies for projection with force and integration. Each includes
polling and excludes command recording and readback. Read measures the
512-byte force download. These timings are distinct from the complete
rendered frame time.

## MiSTer results

The PP64 board running the 16 MHz guest measured a five-frame average of
86.431 ms for Collision with stats hidden. The previous demo took 116.533 ms.
The 512-byte diagnostic force read fell from 5.550 ms to 0.923 ms with
bounded FIFO bursts. No such read is on the normal PP frame path.
The five scenes passed all 1,920 force and state comparisons and all 640
final state comparisons after continuous rendered steps.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
