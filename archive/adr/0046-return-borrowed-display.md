<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0046. Return a borrowed display before task exit

13 December 2026. Implemented.

## Context

[ADR 0028](0028-gui-session-support.md) returns a borrowed display when the
borrower ends or is held. A Lisp demo can close graphics and continue at its
listener. Restoring the display registers alone leaves the lender waiting
and can show a 640-wide game page with a 1024-wide stride.

## Decision

Allow the current borrower to return a live loan explicitly through
[`GraphicsReturn`](../../spec/abi/kernel-v11.md). Use the existing return
event, display binding and ownership transition on each device. The kernel
knows only the lender and borrower. The lender still owns all redraw policy.

## Consequences

Lisp returns its loan when it releases the graphics lease. Its listener
retains the loaded program and can borrow again. Standalone claims, existing
library close semantics and implicit return at task end are unchanged.
Lenders recovering from a lost event must check ownership even when the
borrower is still running.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
