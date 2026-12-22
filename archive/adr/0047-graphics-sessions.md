<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0047. Choose the graphics library per claim

13 December 2026. Implemented.

## Context

[ADR 0038 §10](0038-graphics-v2-contract.md) chose the graphics library at link time.
The MAZE listener can run a native V2 replay, return the display, then run a LIBGFX
demo or another replay. [ADR 0046](0046-return-borrowed-display.md) lets a borrower
return the display while the listener stays alive.

## Decision

Amend the link rule for launchers. A program may link LIBGFX alongside one G2
implementation. Use only one graphics library during a claim. Close the active
session before returning its loan. A new G2 session requires a fresh acquisition.
The caller must keep direct driver writes out of a CORE session.

## Consequences

An open session or retained claim still prevents another G2 open. A successful
loan return allows a later acquisition in the same task. Resources and fences
belong to the original session. Neither the kernel nor the frozen LIBGFX interface
changes. See the [session rules](../../spec/abi/libg2-v1.md#sessions).

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
