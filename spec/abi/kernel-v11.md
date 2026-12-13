<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 kernel ABI v11 · Voluntary display return

This extension to [kernel v10](kernel-v10.md) appends `I32 GraphicsReturn()`
after `ShmClose` at profile export index 122. Earlier shims keep their addresses.

Only the current graphics owner borrowing from a live lender can return a
loan. Every other call returns -1 without changing state. This includes a
second return, a standalone claim and a borrower whose lender has ended.

The caller finishes its graphics session before returning the loan.
On success the kernel revokes started graphics jobs, drops the scene lease,
clears the borrower's restore declaration and ends any console override.
It starts the ordinary [screen return](kernel-v6.md#lending-the-screen)
and returns 0. The calling task continues with its console, memory and
other devices intact. It must acquire again before using graphics.

On V1 the lender owns the display immediately. On V2 the return is
[asynchronous](kernel-v9.md#a-borrowers-return). Until HOLD binds the
lender's pages, nobody owns the display and acquisition returns -6.
The epoch rises once at handover. The lender receives the existing
`0900xx03` event with the borrower's task ID, even if the borrower keeps
running. A later exit by that task causes no second return. After a lost
event, the lender checks `GraphicsOwned()` before using the task state to
distinguish a hold from a return.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
