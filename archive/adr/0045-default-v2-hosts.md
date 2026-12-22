<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0045. Default to Graphics V2 on the host

(Later: V2, the `--graphics v2` profile, became the only graphics hardware. `emulator_1` and `emulator_2` (once
called full V2) are obsolete simulator profiles, and "compact" in this record means V2. See
[ADR 0059](0059-hardware-canonical-v2.md).)

13 December 2026. Accepted by the owner.

## Context

The native GUI, CREATE and the shared graphics libraries ship on the V2 image.
The old build selected V1 for both the system image and new host machines, so a
current checkout still launched the legacy desktop.

## Decision

Default the desktop, monitor and standalone MCP server to the guaranteed minimum
V2 device. Build the V2 system and GUI disks by default. Keep shell startup on the
system disk and select the object desktop for GUI startup. The emulator benchmark
uses its existing V2 comparison capacities. Restore follows the snapshot unless
the caller selects a graphics device explicitly.

## Consequences

This amends the host selection in [ABI v22](../../spec/abi/c-odin-v22.md).
The first emulator remains available through `--graphics emulator_1` and `make run-gui-v1`. Tests that read
legacy registers or assume the V1 snapshot layout explicitly select that device.
The low-level zero-state ABI, FPGA configuration and the removal criteria in
[ADR 0038](0038-graphics-v2-contract.md) stay unchanged.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
