<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# AFTERGLOW

A three-minute production for the native CONS-32 V2 graphics and sound devices.
Run it from the repository root with the desktop simulator and sound enabled.

```sh
PATH="/usr/bin:$PATH" make demo-afterglow
```

Press **1–9** to cue a section, **R** to restart and **Q** to exit. A boot
session starts again when the program exits. Close the window to stop it.
For one playthrough from the shell, use `build/afterglow.img` with the same
graphics options and type `run /DEMO/AFTERGLOW`.

| Key | Start | Section | Effect |
| --- | --- | --- | --- |
| 1 | 0:00 | Awakening | Starfield, opening shutter and dissolving chrome |
| 2 | 0:16 | Liquid metal | A rotating remapped field behind the reflective title |
| 3 | 0:36 | The descent | Twisting tunnel with a travelling circuit pattern |
| 4 | 0:56 | Metropolis | Sunset panorama and a perspective road |
| 5 | 1:16 | Interference | Two moving wave fields indexed into one colour ramp |
| 6 | 1:36 | The machine | A rotating crystal built from twelve textured triangles |
| 7 | 2:00 | Ocean | Moving glass, reflected neon and row-based water ripples |
| 8 | 2:24 | Overdrive | Two-beat cuts accelerating to one cut per beat |
| 9 | 2:44 | Afterglow | Closing titles and dissolve |

## How it runs

[The score](score.py) synthesises drums, bass, pads, an arpeggio and a lead
from a 90-bar arrangement at 120 BPM. The build renders a mono 11,025 Hz
signed 8-bit sample. The 180 seconds of music plus one second of silence
occupy 1,995,525 bytes. Full V2 loads the score into 2 MiB of sample RAM.
On V2 the guest keeps the score in main RAM and [streams](stream.c)
it through a 64 KiB loop in the 256 KiB sample store. Channel zero plays
at a quarter of the mixer rate. The guest refills consumed 1 KiB blocks
and primes the loop again on a jump. [The guest](show.c) computes each cue and its local time
from the playing channel's position. A jump starts a fresh segment at the
requested bar. A missed video refresh cannot accumulate musical drift.

[The art generator](art.py) builds textures, lookup fields, glyph masks and
scanline tables using the Python standard library. The guest uploads the
512 KiB atlas once to VRAM. All texture and row views use `CORE_MANAGED`.
The demo, interactive tests and capture tool use the minimum V2 configuration
with 64 KiB of input TRAM, 16 KiB of map RAM and two 32 KiB output banks.

The tunnel and road share one circuit pattern. The generator places two
vertical copies of its 64 × 64 period beside the tunnel coordinate fields.
At setup the guest makes 64 wrapping views into those same bytes. Selecting
a view scrolls the pattern vertically. This leaves three PP instruction pairs
for each group of four pixels. The first two read the coordinate fields and
apply horizontal scroll. The third samples the circuit and writes the result.

[Pixel programs](effects.c) render a 640 × 360 picture within a 640 × 480
raster. Display Copper changes two palette entries on each picture row.
ROWTAB shifts the water independently. The title, tunnel, road and glass
use two sampled fields as the address for a third texture via TEX.REG.
Setup reuses one 2,056-byte program builder across effects. The
[title](optics.h) uses nine instruction pairs during a dissolve and
six while solid. All generated wave values are positive, so at threshold
zero the letter mask alone selects the same pixels.

[The crystal](crystal.c) uses fixed-point rotation and perspective projection
on the guest CPU. A projected face supplies the inverse affine transform for
a triangular decal. The PP keys out pixels outside that decal. A convex
mesh needs only back-face removal. Texturing within each triangle is affine.

## Verify and record

```sh
PATH="/usr/bin:$PATH" make test-afterglow
PATH="/usr/bin:$PATH" make bench-afterglow
```

The [interactive check](../../../tests/benchmarks/afterglow/controls.py) verifies
sample offsets, sound output and changing pixels after each jump. It compares
the tunnel against a direct wrapped lookup and checks restart and sound
cleanup. The final compact cue runs through two buffer wraps to natural
completion. The V2 GUI test also quits using Q. The [full run](../../../tests/benchmarks/afterglow/main.odin)
boots the demo, follows the sample cursor every refresh, checks for refusals
and fails if any refresh lacks exactly one new publication. Each section
reports the highest FRAME_COST sampled at a blank. A new list can replace the
previous cost before sampling, so the publication counter determines cadence.

In the 64 KiB simulation the original managed port missed 359 refreshes.
The revised show published 10,800 pictures over 10,800 refreshes. These are
simulated timings. Physical memory arbitration remains to be measured in RTL.

With FFmpeg installed, record the simulator's composed RGB output at half the
refresh rate and the stereo mixer at full rate. Run these commands after
building the benchmark. The capture tool also checks playback during recording.

```sh
build/glow-capture build/kernel.c32n build/afterglow-demo.img build/glow-mix.pcm | \
  ffmpeg -y -f rawvideo -pix_fmt rgb24 -s 640x480 -framerate 30 -i - \
    -c:v libx264 -preset veryfast -crf 16 -pix_fmt yuv420p build/glow-video.mp4
ffmpeg -y -i build/glow-video.mp4 -f s16le -ar 44100 -ac 2 -i build/glow-mix.pcm \
  -c:v copy -c:a aac -b:a 160k -movflags +faststart build/AFTERGLOW.mp4
```

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
