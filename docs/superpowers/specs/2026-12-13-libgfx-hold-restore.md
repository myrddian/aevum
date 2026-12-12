<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Restoring a LIBGFX hardware session on Graphics V2

[ADR 0038 §11](../../adr/0038-graphics-v2-contract.md) assigns persistent pages to LIBGFX.
[Kernel v9](../../../spec/abi/kernel-v9.md) binds cleared pages before returning the screen.
The CPU cannot read those pages back. Keep a bounded history in the program's own RAM.

1. Declare restoration after a successful hardware open. Withdraw it at close. Leave the
   V1 driver, panes, lessees and LIBG2 alone. An owner checks ownership and epoch before
   admitting work. While lent, return CONFLICT. After a return, replay once with interrupts
   enabled on a synchronous call. Step admissions and polls cannot replay. With interrupts
   masked, return BUSY and leave recovery pending. A close may discard the history immediately. Never carry an old device fence into the new epoch.
2. Keep the owner's transfers after clipping and expansion, their surface definitions and
   the flip of each accepted batch. Include the direct driver's synchronization copies.
   Record successful raster staging and bitmap uploads in order, including the packed bytes.
   A later upload or handle reuse must leave earlier blits reading their original bytes.
   Reissue the descriptors of an unfinished batch without publishing it early.
3. Reclaim history when two successive flips replace both complete pages. Preserve bitmap
   data and dependencies. Grow the log in 64 KiB pool runs to 2 MiB. Keep tile and map
   copies separately, up to 320 KiB, folding staged halfwords into their logical locations.
   Remember palette writes. Invalidate TRAM, row tables and cached descriptors on handover.
   Save the last submitted scene and its scene Copper moves in five pool pages. On the first
   edit of a 1 KiB chunk since submission, preserve its submitted bytes in a second set of
   runs, up to another 320 KiB. Replay that scene before restoring the newer bytes and draft.
   Keep runs containing bitmap uploads. A transfer into a bitmap pins its input history too.
4. On overflow or allocation failure, drawing continues on the current device. On the next
   handover report CONS32_DEVICE_LOST and require close and reopen. A partial replay must
   also fail visibly. The kernel still saves only its seven registers. Raw MMIO, inherited
   pixels, display Copper, glyph and region state are outside the drawing log.

[LIBGFX v3](../../../spec/abi/libgfx-v3.md#holds-on-v2) defines the calls during recovery.
Verify the actual hold key and GraphicsResume through MCP with `make test-libgfx-hold`. Overwrite the borrower's assets
from the lender, compare both raster pages, check reused upload buffers and the restored
scene, and force the storage failure path. Keep the V1 timing checks and LIBG2 tests.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
