<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0040 · LIBGFXCORE as the public API and G2 as the immediate driver

Accepted 13 December 2026. The [first managed ABI](../../spec/abi/libgfxcore-v1.md)
is implemented alongside the standalone libraries.

The [graphics core and G2 design](../superpowers/specs/2026-12-13-graphics-core-and-g2-design.md)
describes the API, frame assembly, migration and verification.

## Context

[LIBSCENE v1](../../spec/abi/libscene-v1.md) owns the raw session. While it
is open, [LIBG2 v1](../../spec/abi/libg2-v1.md#raw-list-mode) returns BUSY
from `g2_submit`. A game that wants to draw a scene, scoreboard and text
together has to combine their commands itself. Giving each library a device
session would also give each one competing claims on TRAM and descriptor slots.

## Decision

Split the native V2 library described in [ADR 0038 §§10–11](0038-graphics-v2-contract.md)
into two layers. Keep the LIBGFX compatibility path and kernel device layer unchanged.

| Layer | Owns |
| --- | --- |
| Specialist libraries | Scene state, drawing primitives, text layout or custom effects. Each contributes work to a caller's frame through CORE. |
| LIBGFXCORE | The stable public API. One graphics context, resource handles and lifetimes, surface views, residency, bindings, command storage, ordering and frame submission. |
| G2 | The hardware-specific driver. Immediate register and descriptor writes, transfers, command encoding, commit protocol and fence access. |

Applications may use CORE directly. Specialist libraries exchange CORE handles
and share a frame context without linking to each other. The application orders
their contributions and requests one submission. CORE resolves dependencies and
keeps referenced resources live through their last use. Specialists neither
claim the display independently nor commit each other's work.

CORE resolves addresses, validates capacities and assigns slots when resources
are created or bound. Reuse prepared commands across frames and patch changed
words. Recheck dynamic conditions when they can change. Keep expensive command
diagnostics in debug builds.

### Programmable pixels

[CORE](../../spec/abi/libgfxcore-pp-v1.md) accepts versioned pixel programs,
binds their inputs and records draws in the shared frame. Applications and
LIBSCENE use the same execution interface. [LIBPP](../../spec/abi/libpp-v1.md)
is an optional CPU-side assembler. Prebuilt programs work without linking it.
Programs name logical inputs. CORE owns descriptor placement and dispatch.

### Direct G2 access

G2 trusts resolved inputs. It performs no general argument validation, resource
allocation, lifetime tracking or automatic recovery. It retains the device
protocol and the ownership and epoch guards required at the point of writing,
since the kernel can lend the display between preparation and execution.

An expert application may bypass CORE and drive G2 directly. It then owns
address validity, descriptor bounds, residency, synchronisation and handling
device refusals. Direct writes can invalidate CORE's cached bindings. A caller
choosing direct G2 access takes responsibility for the entire working set and
cannot assume CORE's cached state survives those writes.

### Shared surfaces

Sharing a handle preserves the surface's format and memory space. For example,
the current font atlas is 1 bpp in VRAM. A [TEX fetch](../../spec/graphics/pixel-processor-v1.md#tex)
requires 4 or 8 bpp in input TRAM. A caller can request an 8 bpp expansion
in VRAM followed by a LOAD, or provide compatible glyph data up front.
CORE makes conversion and transfer costs explicit and permits reuse of the result.

## Consequences

Expose capabilities through CORE. If a future device adds a second pixel
processor, G2 handles device-specific dispatch and CORE can adapt scheduling.
Existing callers should retain their drawing order, pixel results and fence
semantics. Direct G2 callers accept hardware-specific dependencies. This
decision leaves the processor count and hardware timing open.

The existing LIBG2 v1 ABI retains its documented checks. Introduce the trusted
driver boundary explicitly during migration. The first integration test should
combine a cached scene with a HUD in one frame, verify published pixels and
compare guest submission time with the [cached raw baseline](../research/perf-log.md#bulk-sprite-moves-and-libg2-surface-tracking).

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
