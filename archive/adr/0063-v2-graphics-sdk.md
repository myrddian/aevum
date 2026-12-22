<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0063. Target V2 hardware in the guest graphics SDK

(Later: V2, the `--graphics v2` profile, became the only graphics hardware. `emulator_1` and `emulator_2` (once
called full V2) are obsolete simulator profiles, and "compact" in this record means V2. See
[ADR 0059](0059-hardware-canonical-v2.md).)

## Decision

The [MiSTer contract](../../spec/devices/mister-compact-v2.md) defines V2.
[ADR 0059](0059-hardware-canonical-v2.md) applies to guest graphics libraries
as well as host defaults. This amends the single-object dispatch rule in
[LIBGFX v3](../../spec/abi/libgfx-v3.md#the-driver-layer) and the feature
probe in [LIBG2](../../spec/abi/libg2-v1.md#sessions).

The default SDK and the objects in the V2 system image open only on V2.
Check the CPU aperture, SYSTEM_FEATURES and inline command processor
before acquiring graphics. Refuse an incompatible machine with
`CONS32_DEVICE_FAULT_UNAVAILABLE`. Keep existing symbols and status values
so ports can still compile and detect unsupported operations.

## Migration

Use `make compat-graphics` for software shared with the `emulator_1` image,
programs still tested on `emulator_2`, and differential tests.
This is one compatibility build with the previous device dispatch.
It shares implementation files with the SDK. Avoid adding features to
the historical backends. New applications link the ordinary objects.
The emulator selectors, register names and old captures remain readable.

## Temporary COPY policy

V2 reads a complete 128-byte sector for each source byte of a blitter COPY.
The libraries may use the [pixel processor](../../spec/abi/libgfx-v3-frames.md#v2-bitmap-copies)
for independent bitmap draws. A hidden front-page copy can be dropped when
the first operation replaces the entire raster. Callers supplying raw lists
and CORE commands retain control of PP scheduling.

Once hardware packs COPY reads, remeasure the same workloads, revisit
the policy and update the host warning. Keep the pixel comparisons and
check the resulting traffic with `make test-v2-copy`.
