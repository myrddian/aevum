<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0041. VRAM-backed input and map views

13 December 2026. Simulator experiment requested by the owner. Amends the
explicit-only TRAM rule of [ADR 0038](0038-graphics-v2-contract.md) for marked
surfaces. The [measurements](../research/perf-log.md#live-managed-tram-against-the-oracle)
motivate trying this in the live renderer. The physical implementation is open.

## Decision

A managed surface supplies the authoritative VRAM address, stride, format and
bounds of a read-only PP view. LOAD to it is advisory. Discarding every hint
must leave samples, draws and list order unchanged. A hint never binds a range,
pins storage or transfers ownership. Its source can even name a different range.
Validation still checks descriptors and clipping. Demand always wins.

Legacy lists can LOAD scratch, change or release their source, and later MOVE,
STORE or sample the old bytes. Making those copies optional would break existing
binaries. Keep unmarked scratch semantics. Keep the frozen LIBGFX interface and
its compatibility admission rules. Its V2 scene builder now emits advisory LOADs
and binds VRAM directly. LIBG2 exposes the binding without requiring a LOAD.

## Implementation boundary

The [C model](../../hardware/devices/gfx2_cache.c) keeps only persistent tags.
Valid lines alias coherent VRAM. The old scratch arrays retain their contents.
This is a logical capacity experiment. It grants managed views the configured
input and map capacities even alongside explicit scratch. A physical design
must budget for mixed use or fall back to uncached reads. No extra bank or
port has been approved.

An RTL implementation must preserve read values, upload exclusion, ordering
and completion. It can bypass, replace or prefetch. Do not translate the C
tag arrays, invalidation loops, snapshot packing or simulated fill arithmetic
into required datapaths. In particular there is no predictive cost circuit.
Use board measurements to choose tag width, banking, burst length and
arbitration. A second PP remains a separate decision.

Use [two-way LRU](../research/perf-log.md#two-way-managed-tram) by default in
the simulator. Keep direct mapping selectable for comparison. Both use 128-byte
lines at the same data capacity. Demand promotes a line on use. A setup hint
can fill a vacancy without displacing a line or promoting a hint hit. Preserve
recency across snapshots. Associativity remains invisible to the guest API.

The experiment assumes free hits, serial 128-byte fills, and no DDR contention.
The minimum machine needs only 80 KiB of managed data capacity in the small
scene. Flux Tunnel also exercises a working set larger than that capacity.
Neither result establishes an FPGA area or refresh-rate guarantee.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
