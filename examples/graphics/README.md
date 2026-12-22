<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Flux on the two graphics devices

Run one target at a time from the repository root. Close the desktop window to stop
a boot demo. The kernel restarts its session program if you quit it in the guest.

```sh
PATH="/usr/bin:$PATH" make demo-flux-v1
PATH="/usr/bin:$PATH" make demo-flux-v2
PATH="/usr/bin:$PATH" make demo-flux-tunnel
```

The first two rotate and zoom the same ringed planet at 640 × 480. [V1](flux/v1.c)
reorders the 256 × 256 texture into 1,024 tiles and enables wrap on affine BG1.
[V2](flux/v2.c) uses LIBG2 raw mode to load the packed texture into input TRAM once.
Its single pixel instruction pairs `TEX.AFF` with `OUT`. Both use the same
[16.16 transform](flux/motion.c), with one turn every 512 frames.

The third demo flies down a 640 × 352 tunnel. [The asset generator](flux/art.py)
stores angle and logarithmic depth for each screen pixel. V2 adds roll and travel
to these values, samples the wall with `TEX.REG` and shades it by depth with
`BANK`. The maps and packed wall take 472 KiB of the oracle's 512 KiB input TRAM.
V1 can vary the affine matrix per scanline. Its background hardware cannot use
two fetched values as the next texture address at every pixel.

For shell access, use `build/flux.img` with the same kernel and graphics options.
Run `run /DEMO/FLUX1` on V1, or `run /DEMO/FLUX2` and `run /DEMO/TUNNEL` on V2.
Use the full uppercase paths. Q or Ctrl-C returns to the shell.

```sh
PATH="/usr/bin:$PATH" make bench-flux
PATH="/usr/bin:$PATH" make compare-flux
```

The first times setup and 120 frames of each demo. The second pauses the two
affine programs at each publication for a full turn and compares their composed RGB
bytes with `cons32-gfxdiff`. Both targets are opt-in.

# Prepared graphics jobs

LIBGFX lets a guest prepare a job early and launch it later. Each job copies its
input during preparation, then keeps one sequencer channel until the guest closes
the handle. Its COPY uses normal bus grants. Poll its status while doing useful CPU
work, or wait with a finite timeout when the result is needed.

## Upload the next room’s tiles

During loading, call `gfx_tile_upload_prepare` with the destination tile index and
word-aligned tile bytes. Once the scene renderer and Blitter are idle, call
`gfx_prepared_start`. Compute the new room’s collision map or update game state
while the tiles copy. Check for DONE, close the handle, then submit a scene that
uses the new tiles. If hardware refuses the copy, inspect the committed word count
and prepare a retry once the lock clears. The runnable example uploads 64 KiB and
checks that the transfer progresses while it builds its collision map.

The benchmark saw a 27% shorter joint upload and computation window with 64 KiB
already staged. The preparation cost reversed the gain when charged to the same
window. For small ordinary uploads, use `gfx_tile_upload`. [Tile benchmark](../../archive/research/sequencer-tile-upload.md)

## Change a room’s palette and display layout together

Use `gfx_display_capture` to start with the current settings. Edit the palette,
presentation, glyph or region fields in that bank, then call `gfx_display_prepare`
with the desired future video frame. Launch with enough lead for the bank to stage
and arm. Check `published` to confirm it reached the frame, then close the handle
after terminal completion. The runnable example changes the scene palette and
presentation origin together and demonstrates cancelling a second armed update.

Use this operation for coordinated frame changes. For a small isolated palette
edit, `gfx_scene_palette_set` has less setup. [Frame publication benchmark](../../archive/research/sequencer-frame-publication.md)

## Run the guest example

```sh
make build/gfx-prepared build/cons32-desktop build/kernel.c32n build/shell.img
cp build/shell.img build/gfx-prepared.img
build/cons32-disk build/gfx-prepared.img put build/gfx-prepared /BIN/GFXPREP
build/cons32-desktop --disk build/gfx-prepared.img build/kernel.c32n
```

Enter `run gfxprep` at the guest prompt. It reports the copy progress, the target
frame and the armed cancellation result. `make test-libgfx` exercises the same
program on a scratch disk. [Guest source](guest/prepared.c) · [Full API](../../spec/abi/libgfx-v1.md#prepared-graphics-jobs)

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
