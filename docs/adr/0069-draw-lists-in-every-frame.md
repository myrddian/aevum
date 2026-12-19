<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0069. Draw lists run on the GPU in every frame

Status: accepted, 2026-12-19. Amends [0067](0067-libkit-draw-commands.md), which named a tiled frame
as a place with no GPU path.

## Context

Under 0067 a draw list reached the GPU only for a window on the DESKTOP frame: `GpuReady` in
`system/gui/draw_gpu.HC` required `ON_DESK`, and every tiled frame ran lists in software. The GUI
boots into the tiled MAIN frame unless `DESKTOP=ON`, and TERM, the LIBKIT terminal, fills a tile
there. In software its smooth text is thresholded to two colours and each step costs a software
run and an upload. The owner decided on 2026-12-19 that the GPU path runs in every frame
([the TERM design](../superpowers/specs/2026-12-19-terminal-app-design.md#the-gpu-path-in-every-frame)).

## Decision

- **Ready in the shown frame.** A pane's lists run on the GPU when it is in the shown frame, DESKTOP
  or tiled, and has a live texture; the other conditions of `GpuReady` (no loan, no failure, no
  image awaiting its first copy, no expose still to post) stay.
- **Hidden frames skip their lists.** A list for a pane whose frame is not shown, or any list while
  the display is lent or being opened again after a loan, is checked and dropped (`DrawSkip`,
  `system/gui/draw_service.HC`): neither the screen nor the GUI's copy changes, and no software run
  is spent on a window nobody sees. When its frame is shown again (`DrawShown`), or the display
  comes back (`DrawLost`), the pane is exposed and its client draws it whole, on the GPU path.
- **A texture for a tiled pane that draws lists.** At the start of a tiled frame (`TileBegin`,
  `system/gui/tile_gpu.HC`), each shared pane of that frame that has bound a command allocation
  gets a texture of its whole surface, as a desktop window does (`PaneTexture`,
  `system/gui/compose.HC`). Its image then views that texture instead of the staging allocation,
  and the texture is drawn once from the GUI's copy. Text panes, pixel panes and shared panes that
  only present pixels keep the staging path untouched.
- **Composed by copy.** A textured tiled pane is composed with one `draw_copy` from its texture to
  the draw page (`ScreenCopy`, `system/gui/staging.HC`). On the GPU path the texture is current and
  the GUI's copy stale, so its damage is copied without an upload; off it, the damage is uploaded
  into the texture first. A step's bounds, shown when the step ends, join the pane's patch, which
  the frame copies, where DESKTOP turns them into damage.
- **Holds and textures follow the shown frame.** The frame hold for an open step (`DrawHold`)
  applies to whichever frame is shown and counts only its panes. Retired textures are released at
  the start of any frame, so a tiled pane can be resized again without waiting for a DESKTOP frame.
  Showing another frame keeps a pane's texture; closing a tiled pane or giving it a new size
  retires it, as closing a desktop window does.
- **No room, no texture.** A texture the device cannot allocate in a tiled frame leaves that pane on
  the software path; it is not a frame failure.

## Rejected

- **Tiled frames composed by `DeskDraw`.** One compositor for both kinds of frame would share the
  hold, expose and damage code entirely, but tiled frames draw text panes, pixel panes and the
  pane chrome by a different path, and moving them is a rewrite of the tiled compositor.
- **A texture for every tiled shared pane.** Simpler to state, but it costs VRAM and changes the
  path of windows that never send a list, for no gain.
- **A texture made at the first list.** The first list of a new or resized pane would then run on
  the GPU too, but making textures inside a list's turn needs the release and pinning rules of a
  frame start in the request path. Kept for later if the first redraw after a resize proves slow.

## Consequences

TERM and other LIBKIT windows in tiled frames get smooth text and the GPU's step costs, as on
DESKTOP. 0067's rule that both paths give the same pixels holds for Classic text only; Smooth text
is thresholded on the software path. The first list of a tiled pane, and the first after each
resize, still runs in software, because its texture is made at the next frame start: its smooth text
is thresholded until the client draws it again. Each list-drawing tiled pane holds a texture of its
surface's size while the GUI runs, also while another frame is shown, so VRAM use grows with such
panes across frames. No cap bounds that use yet: with many such frames VRAM can run out, and a
DESKTOP texture that then fails to allocate fails every DESKTOP frame; this is tracked, not fixed
here (final review I3). `tests/integration/gui/draw.py` now expects the GPU path in MAIN as well, and
`tests/integration/gui/term_tile.py` checks smooth shades in a tile and a frame switch that keeps
the tile's texture.
