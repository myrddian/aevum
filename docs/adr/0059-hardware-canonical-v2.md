<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0059. Use the MiSTer hardware contract for V2 emulation

## Decision

The [compact build 51 RTL](../../spec/devices/mister-compact-v2.md) defines
guest-visible V2 behavior. The monitor, desktop and standalone MCP server
select it on a fresh launch by default and with `--graphics v2`. This
amends [0045](0045-default-v2-hosts.md) and the emulator scope of
[0050](0050-mister-compact-v2.md). Build 52 experiments remain separate.

A guest reads graphics version 2, SYSTEM_FEATURES 8 and status bit 10.
RAM and VRAM are each 16 MiB. Input TRAM is 64 KiB, map RAM is 16 KiB
and the two output banks are 32 KiB each. Use the two DMA lists and
the twelve-voice PCM endpoint. Drawing uses one indexed raster and
palette Copper. The console has a private font. Guest font reads are
refused. Unsupported scene, glyph, region and lending requests must
remain observable by software.

## Compatibility

`--graphics v2-full` selects the previous configurable V2 reference
machine, including size overrides and historical profiling experiments.
`--graphics v1` selects the legacy machine. Low-level callers keep
their original explicit selectors and zero-state behavior. Format v19
snapshots keep their existing interpretation on implicit restore.
Compact machines reject v19 save and restore because that format lacks
the compact execution cursor, list state and sound rows.

## Evidence and limits

Replay the [port capture](../research/mister-compact-probes.csv) in
`build/gfx2-tests`. Run `make test-graphics-v2-hosts` for the default
image, MCP state and full-profile snapshot round trip. See the
[alignment notes](../research/mister-emulator-alignment.md) for the
measured hardware, verification cases and remaining timing work.

The compact emulator applies effects per issued command. It estimates
service time, including packed writes and band export overlap. RAM
refresh, DDR contention, scaler switching and sub-sample sound events
are not cycle-accurate. Use RTL and board runs for throughput claims.
