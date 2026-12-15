<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0062. Allow a cooperative raster handoff on compact V2

## Context

The compact GUI owns the only raster. A full-screen game launched in
a GUI shell needs an exclusive graphics claim. The full V2 lending
protocol saves state and binds a working bank using facilities that
[compact hardware](0059-hardware-canonical-v2.md) lacks.

## Decision

Add a [one-shot offer](../../spec/abi/kernel-v14.md) for a restoring
owner. Reuse the existing owner, borrower, epoch and console event
machinery. Drain outstanding work at acquisition. On return the GUI
recreates its views and repaints from retained RAM. Keep CORE program
handles across epochs and rebuild their device bindings.

## Consequences

Games use the ordinary acquire and return paths. The GUI continues
servicing clients during the handoff. Exit returns to the same desktop.
The kernel needs no device snapshot or save task. GraphicsLend, HOLD,
resume, scene leases and hardware regions remain unavailable on compact.
A game requiring those features still needs the reference profile.
