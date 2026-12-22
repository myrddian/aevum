<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0039 · Opt-in pipelining for existing scene records on V2

Proposed 13 December 2026. Implemented on the graphics benchmark branch.

## Context

The measurements below describe the original V2 scheduler. For the implemented handoff see
[ADR 0038 §13](0038-graphics-v2-contract.md). A newer start can precede the previous
publication, so the driver must track the actual published fence independently.

V1 starts a scene on submission. V2 starts it at a vertical blank and can
publish it and start the next one at the same later blank. The V1-style
scene submit on V2 returns busy until publication. Even a caller that
waits only for start misses that opportunity. In Robo-Soccer this limited
the V2 driver to 56 scene swaps per 120 blanks.

## Decision

Make one exception to [ADR 0038 §10](0038-graphics-v2-contract.md) for a
V2-only [LIBGFX v3 frame call](../../spec/abi/libgfx-v3.md#new-calls),
`gfx_scene_submit_next`. It submits the existing scene record once the
previous set has started. A buffered owner can flip the raster with that
scene so a scoreboard and the action it describes appear together.

The frozen calls keep their signatures, admission rules and results.
Programs still link one graphics library. LIBGFX owns the scene record,
sprite budget, residency plan and working set. Reusing them here avoids
duplicating the V1 scene interface in LIBG2. New rendering features,
programmable lists and assets remain in LIBG2.

## Consequences

The call requires a buffered V2 owner. Programs using both devices select
the path with `gfx_caps`. A program requiring visibility, including a
hidden first frame before reveal, must still wait for publication. Programs
that opt in must link the new library. Existing binaries need relinking
to pick up the corrected fence tracking and sleeping waits.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
