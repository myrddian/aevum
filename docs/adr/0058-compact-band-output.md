<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0058. Keep automatic band output on compact MiSTer

(Later: V2, the `--graphics v2` profile, became the only graphics hardware. `emulator_1` and `emulator_2` (once
called full V2) are obsolete simulator profiles, and "compact" in this record means V2. See
[ADR 0059](0059-hardware-canonical-v2.md).)

## Context

The [V2 command list](../../spec/graphics/command-list-v1.md) has two ways
to transfer scratch data to VRAM. `ENDB` stores the rows the PP just drew.
An explicit `STORE` can copy an arbitrary rectangle from any scratch space.
Compact hardware previously routed both through the general blitter.

The [software audit](../research/compact-v2-band-writes.md#1-software-evidence-and-compatibility)
found no application calls to `core_store` and no explicit `STORE` in the
12 guest traces sampled. Nine of those programs issued `ENDB`. The reference
component tests exercise both commands. Third-party raw lists may do so too.

## Decision

Amend the [compact profile](0050-mister-compact-v2.md) only. The CP still
resolves the target and orders each automatic band write. Reserve that
operation for `ENDB` so the writer can rely on a known source bank and
row layout. Remove explicit scratch-to-VRAM copies from the guest command
set on this profile. Preserve `LOAD`, scratch `MOVE` and VRAM blits.

Keep the [CORE entry point](../../spec/abi/libgfxcore-v1.md#a-frame).
Cache the profile on acquisition and restore. Refuse valid explicit stores
before recording. Direct lists retain the one-word encoding for decoding
and skipping. Execution reports a recoverable [TRANSFER error](../../spec/devices/mister-compact-v2.md#graphics-submission-and-errors).

## Consequences

Existing band renderers need no list edits. An application that depends on
reading back input or map RAM must keep a copy in VRAM or main memory, or
use the full V2 profile. `ENDB` can only store the current output band.
Full V2 keeps its original commands, exported symbols and transfer tests.
