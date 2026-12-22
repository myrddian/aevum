<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0049. Rebind a closed CORE session on a retained graphics claim

13 December 2026. Implemented.

## Context

The BASIC prompt survives STOP, Esc and the end of a program. It needs to
close graphics to show the console and reopen graphics on CONT or RUN.
A desktop borrower can return its loan. In the standalone shell the claim
lasts until the interpreter exits.

## Decision

Amend [ADR 0047](0047-graphics-sessions.md) for the managed driver only.
After CORE closes its context, the same task can bind a new managed
context in the same mode on the same ownership epoch. The driver checks
the kernel claim again and publishes a fresh bind frame. Handles from the
previous context remain invalid.

## Consequences

Direct G2 callers retain the one-session-per-claim rule. An open session,
a different library's claim or a mode change on a retained claim still
returns BUSY. After a loan return, reacquisition follows ADR 0047.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
