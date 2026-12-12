<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# Graphics V2 advisory TRAM experiment implementation plan

Use Superpowers executing-plans for this host experiment.

**Goal** — Measure demand caching first, then the effect of treating existing LOADs
as optional prefetch hints. Software can assume no residency guarantee. Every hint
may be ignored. Preserve the current guest contract and snapshots.

**Architecture** — Collect ordered samples during the real effect walk. Replay the same
stream offline under several cache configurations. Keep input and map capacities separate.
Use the Phase 1 [profile](../../../spec/abi/gfx-profile-v1.md) for baseline costs and
the existing [PP workloads](../../research/perf-log.md#graphics-v2-pixel-processor-profile).

**Tech stack** — C17 observation, Odin trace export and replay, Python reporting.

### Task 1 · Recover the addresses

- [x] Add an opt-in bounded trace to `hardware/devices/gfx2_profile.c` through
  `hardware/include/cons32_machine.h`. Record LOAD source and destination rows,
  PP and ROWTAB reads, uploads, CP writes and band stores. Fail closed on scratch
  operations outside the experiment.
- [x] Export through `simulator/machine/tram_trace.odin` and the two Phase 1 hosts.
  Use `PATH="/usr/bin:$PATH" make bench-tram-v2` to run the same workloads as
  `tests/benchmarks/pp-v2.sh`. Compare JSONL files with the untraced run.

### Task 2 · Replay without guest feedback

- [x] Exercise cold fills, conflicting addresses, overwritten TRAM, separate spaces,
  cross-line reads, invalidation, malformed records and ignored hints with synthetic
  inputs outside `make test`.
- [x] In `tools/trambench` translate each sampled byte to its most recent LOAD source.
  Reject missing or stale mappings. Track direct and two-way LRU caches for 32, 64,
  128 and 256 B lines. Carry warm tags across frames, invalidate writes and count
  all fills including speculative fills. Compare accepting all LOAD hints against
  accepting them only outside band loops. Keep explicit output bands.

### Task 3 · Compare and report

- [x] Join the replay to the frame profiles in `tests/benchmarks/tram-v2.py`.
  Preserve the non-LOAD cost. Sweep fixed fill overheads at eight bytes per edge.
  Compare against the same transfer pricing for explicit loads.
- [x] Log measurements, limitations and the next owner decision in
  `docs/research/perf-log.md`. Run `PATH="/usr/bin:$PATH" make test` and
  `PATH="/usr/bin:$PATH" make check`. Leave the work local.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
