<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 kernel ABI v12 · Console scrollback

This extension to [kernel v11](kernel-v11.md) appends
`const ConHistory *ConScrollback(int32_t id)` at profile export index
123, after `GraphicsReturn`. Earlier shims keep their addresses.

The first successful call enables scrollback on a text console owned by
the calling task. The kernel allocates nine pages and returns a read-only
mapping. Repeated calls return the same address until the owner frees the
console or exits. A call on the system console, a pixel console, another
task's console or an invalid ID returns NULL, as does an allocation failure.
The live console still works without scrollback.

The [header](../../kernel/include/kernel.h) defines the mapping in order.

| Field | Meaning |
| --- | --- |
| `serial` | Unsigned 32-bit number of rows scrolled out since enabling, modulo 2³² |
| `count` | Unsigned 32-bit number of retained rows, saturating at 128 |
| `rows[128][256]` | CP437 and attribute byte pairs in the same order as ConCells |

The row at distance *d* above the live grid, for 1 ≤ *d* ≤ count,
is at `(serial - d) % 128`. Only these slots are defined. The writer
copies the outgoing row before blanking it, pads through column 127
with spaces of attribute 07, then publishes the new serial under the
kernel lock. A reader combining history with a live ConCells read checks
the serial again afterwards and retries if it changed.

ConClear and ConResize preserve existing history and add no rows.
Old rows do not reflow. Readers use their current width. ConRows,
ConCells, ConChanged, input, the task cursor and the host console
record continue to refer to the live grid.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
