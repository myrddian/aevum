#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: libgfx_hold.sh MCP KERNEL DISK-TOOL SYSTEM-IMG PROBE
# Hold a LIBGFX borrower, overwrite its uploads, resume it and inspect both pages.
set -eu

mcp=$1
kernel=$2
disk_tool=$3
system_img=$4
probe=$5

scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"libgfx-hold-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=50000000
GRAPHICS_ARGS='--graphics emulator_2 --tram-input-kib 512 --tram-map-kib 64'

# shellcheck source=tests/integration/kernel/session.sh
. "$(dirname "$0")/session.sh"

cp "$system_img" "$scratch/hold.img"
"$disk_tool" "$scratch/hold.img" put "$probe" /BIN/TST/GFXHOLD

hold() {
    start "$1"
    keys "run /BIN/TST/GFXHOLD $1\n"
    clocks "${2:-140000000}"
    for code in 224 226 69; do
        push $((16842752 + code))
    done
    for code in 69 226 224; do
        push $((16777216 + code))
    done
    clocks 80000000
    screen
}

# Only h masks interrupts and tests the BUSY response with IE clear.
protected=$kernel
kernel=${SUPERVISOR:-$kernel}
hold h
call frame_read '{"x":0,"y":0,"w":32,"h":1}'
clocks 100000000
call frame_read '{"x":32,"y":0,"w":24,"h":1}'
call frame_read '{"x":0,"y":0,"w":16,"h":1}'
screen
finish "$scratch/hold.img"
jq -e -s 'map(select(.id == 1002))[0].result.structuredContent.lines as $l |
    ($l | any(. == "GFXHOLD restored")) and ($l | any(. == "GFXHOLD back"))' "$out" >/dev/null ||
    fail "resume: $(jq -s -c 'map(select(.id == 1002))[0].result.structuredContent.lines' "$out")"
jq -e -s 'map(select(.id == 2001))[0].result.structuredContent.rows ==
    ["337799" * 8 + "4488cc" * 8 + "aa3300" * 8 + "22bb00" * 8] and
    (map(select(.id == 2002))[0].result.structuredContent.rows ==
    ["aa3300" * 8 + "22bb00" * 8 + "5533cc" * 8]) and
    (map(select(.id == 2003))[0].result.structuredContent.rows == ["662288" * 16])' "$out" >/dev/null ||
    fail "pages: $(jq -s -c 'map(select(.id >= 2001) | .result.structuredContent.rows)' "$out")"

kernel=$protected
hold c 220000000
call frame_read '{"x":0,"y":0,"w":4,"h":1,"layer":"raster"}'
finish "$scratch/hold.img"
jq -e -s '(map(select(.id == 1001))[0].result.structuredContent.lines | any(. == "GFXHOLD direct")) and
    (map(select(.id == 2001))[0].result.structuredContent.rows == ["280c0000"])' "$out" >/dev/null ||
    fail "direct: $(jq -s -c 'map(select(.id == 1001 or .id == 2001) | .result.structuredContent)' "$out" | tail -c 800)"

hold x
finish "$scratch/hold.img"
jq -e -s 'map(select(.id == 1001))[0].result.structuredContent.lines |
    any(. == "GFXHOLD lost and reopened")' "$out" >/dev/null ||
    fail "overflow: $(jq -s -c 'map(select(.id == 1001))[0].result.structuredContent.lines' "$out")"
echo "libgfx hold: both pages, scene, pending edits, uploads, compaction, LOST and reopen passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
