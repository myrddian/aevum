<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# The V2 graphics SDK

Which library to link for V2 graphics, and how to check and measure the result. [Libraries](../software/libraries.md) explains the stack.

[MiSTer hardware](../../spec/devices/mister-compact-v2.md) defines V2. The emulator
defaults to that machine. `make v2-graphics` builds LIBGFX, LIBG2, its debug
build and the CORE driver for V2. The standard image installs them under
`/SYS/LIB`. Opening them on the obsolete `emulator_1` or `emulator_2` profiles returns
`AEVUM_DEVICE_FAULT_UNAVAILABLE`. For porting and regression comparisons,
`make compat-graphics` places the old dispatch build of LIBGFX in `build/compat/`.
Several prebuilt programs shared with legacy images still link that build.
LIBG2 and the driver offer only what V2 has. Their builds in `build/cost/` are for
benchmarks that read device cost, which only `emulator_2` reports.

Large independent 8-bit bitmap copies in LIBGFX and LIBG2 can use the PP.
See the [copy rules](../../spec/abi/libgfx-v3-frames.md#v2-bitmap-copies) for
clipping, transparency and fallbacks. Use `make test-v2-copy` to check
traffic and pixels. The MCP `gfx_profile` reader flags expensive scalar copies.

[LIBSCENE](../../spec/abi/libscene-v1.md) builds native V2 tile and sprite lists for the full
640 × 480 or 1024 × 768 raster. Link `LIBSCENE.O` with `LIBG2.O` from the V2 image.
`make test-libscene` checks published pixels and `make bench-libscene` compares
[guest and device costs](../../archive/research/perf-log.md#libscene-and-hand-written-v2-lists)
for individual sprite moves, bulk moves and hand-written lists at both sizes.

For a shared V2 frame, link [LIBGFXCORE.O](../../spec/abi/libgfxcore-v1.md) and
[LIBG2DRV.O](../../spec/abi/libg2-driver-v1.md). Add [LIBSCENE2.O](../../spec/abi/libscene-v2.md)
for tilemaps and sprites, [LIBDRAW.O](../../spec/abi/libdraw-v1.md) for transfers,
[LIBTEXT.O](../../spec/abi/libtext-v1.md) for glyph masks and [LIBPP.O](../../spec/abi/libpp-v1.md)
to assemble [custom pixel programs](../../spec/abi/libgfxcore-pp-v1.md).
[LIBMATH.O](../../spec/abi/libmath-v1.md) shares standard and custom byte tables
between CPU code and PP REMAP. Try `run lutlight` in the V2 shell for a
[moving light](../../examples/graphics/lutlight/main.c) with a two-pair pixel program.
The [mixed guest](../../tests/graphics/mixed.c) shows the whole stack in one commit.
`make test-gfxcore` checks both resolutions and device recovery.
Use [optional compiled lists](../../spec/abi/libgfxcore-v1.md#optional-compiled-lists)
to submit a prepared scene directly or start a frame with it and add a HUD.
`make bench-scene2` compares raw lists, standalone bulk, ordinary CORE and
compiled submission. `make profile-scene2` breaks down
[guest CPU time](../../archive/research/perf-log.md#compiled-core-lists).
Use `make bench-scene2-pp` for the [1024 × 768 pixel processor trace](../../archive/research/perf-log.md#compiled-scene-throughput).
