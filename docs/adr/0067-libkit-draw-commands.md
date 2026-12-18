<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0067. LIBKIT sends the desktop draw commands

## Decision

LIBKIT no longer draws pixels into its window and presents them. It records each step as a list of
drawing commands (fill, copy, pixels, keyed pixels, style and text) and sends it in a gui.v1
request, type 17 (`gui_draw`). The desktop runs the list into the window's image on the V2 GPU:
fills and copies as `draw_fill` and `draw_copy`, pixels through a staging ring and a `draw_copy`,
and text through the PP tile program. Where it has no GPU path (a lent display, a tiled frame, a
lost image) it runs the same list in software into its copy of the window. The result is the same
pixels on either path. V2 is the only hardware; the older `emulator_1` and `emulator_2` profiles
no longer exist and take no part in this decision.

Design: [the spec](../superpowers/specs/2026-12-18-libkit-draw-commands-design.md). Plan:
[the plan](../superpowers/plans/2026-12-18-libkit-draw-commands.md). Protocol:
[libgui-v1](../../spec/abi/libgui-v1.md). Results: the perf log's
[LIBKIT draw commands](../research/perf-log.md#libkit-draw-commands).

Rules the protocol keeps:

- **The desktop never refuses a list later.** A desktop that knows type 17 accepts well-formed
  lists for a window's whole life, whatever its frame or display path; after a loan, a tiled frame
  or a GPU failure it changes path, not the client. Only a desktop without type 17 refuses, with
  `KERR_INVALID` to the first list, and LIBKIT then presents pixels for that window's life. A
  window never changes mode midway.
- **Expose.** When the desktop loses or replaces a window's image, or has to run a list in a stale
  copy, it posts `GUI_EVENT_EXPOSE` and the client redraws the whole window. A full event queue
  does not lose the event: the desktop posts it again each turn until it is delivered, and
  keeps that window off the GPU path, running its lists in the stale copy, until it is, as the
  first GPU list would otherwise show the stale image as current.
- **Copy first.** The client can write its command range while the desktop reads it. The desktop
  copies the list into its own memory, then validates and runs only the copy.
- **Long steps.** A step that does not fit in the 16 KiB command allocation goes as several
  lists, all but the last with the continues flag. Each runs at once, but the window is
  composited only after the last, so a step never shows half done. On the GPU path the window's
  texture is half drawn meanwhile, so the desktop composes nothing until the last list, for at
  most 250 ms once per step; then it shows the step as it is and each later list as it comes, so
  a client cannot stop the desktop.
- **Text is batched.** A tile-program draw for each run is too dear: the spike measured 49,000
  to 103,000 cycles for a 100-glyph row, against 13,800 to 14,800 with ten rows in one band. The
  desktop collects runs, grouped by place on the 8-pixel tile grid and clip, and draws a batch as
  one band, flushing it before any command that touches one of its runs.

## Rejected

- **Desktop-hosted controls.** The desktop would own a text grid, list or tree and apps would
  send data, so scrolling, hover and selection need not wake the app, which fits the object
  direction. Rejected for now: controls would live in two places and every kind needs its own
  protocol. It can come later on top of this one.
- **Desktop-side scrolling only** (a `GUI_SCROLL_RECT` request). Started and dropped: it saves
  only the desktop's upload of a scrolled view, about 2M of 10M, and its copy primitive is part of
  this design anyway.
- **Pixels and presents with in-client scrolling.** The earlier work
  ([pixel scrolling](../research/perf-log.md#create-code-scrolling-by-moving-pixels)) cut a wheel
  notch from 15.0M to 13.5M cycles of latency, which left the client's drawing and the desktop's
  copy and upload as the cost.

## Consequences

A wheel notch in CREATE's code view fell from 15.0M cycles of latency (CREATE 8.8M plus GUI2 5.2M
by profile) to 2.83M (about 1.1 to 1.3M by profile), and a whole code view redraws in 1.88M. Every
LIBKIT control and app gains without changing its drawing code; programs that draw their own
pixels without LIBKIT do not. The software executor stays as the reference and the fallback, and
the two paths are tested for equal pixels (`make test-create-replay`, in `make test-slow`). The
desktop owns a command allocation, a staging ring and a batch of text runs for each window, and
must handle expose correctly. LIBKIT's per-pixel `kit_icon` is now the largest remaining cost of a redraw that
touches the toolbar.
