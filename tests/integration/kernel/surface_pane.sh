#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: surface_pane.sh MCP KERNEL.c32n SYSTEM-IMG
# A program's pixels in a pane on the real kernel through MCP. /BIN/TST/SCENEPANE
# (tests/kernel/programs/scenepane.c), run from SHELL, owns the raster and makes a pixel console.
# A second SCENEPANE finds the screen refused to it, draws in that console and reports the damage.
# The owner uploads the pixels and copies them into a 160 x 120 pane, half the console's size.
# While it waits for a key, frame_read shows the picture inside the pane only.
set -eu

mcp=$1
kernel=$2
system_img=$3
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"surface-pane-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=5000000    # one command
PANE_CLOCKS=150000000  # two loads of SCENEPANE and its frame
GRAPHICS_ARGS='--graphics v2'

# shellcheck source=tests/integration/kernel/session.sh
. "$(dirname "$0")/session.sh"

result() {
    jq -c -s "map(select(.id == 2000 + $1))[0].result.structuredContent.rows" "$out"
}

start pane
cmd 'run /BIN/TST/SCENEPANE' "$PANE_CLOCKS"
call frame_read '{"x":196,"y":116,"w":32,"h":1}'
call frame_read '{"x":340,"y":100,"w":40,"h":1}'
call frame_read '{"x":200,"y":218,"w":2,"h":4}'
keys 'x'
clocks "$STEP_CLOCKS"
screen
finish

expect_lines 1 '/> run /BIN/TST/SCENEPANE' 'SCENEPANE surface published'
expect 2 'SCENEPANE surface published' '.[0:2] == ["exit 0", "/>"]'

# Raster pixels 196 to 199 lie left of the pane. The picture starts at 200, and the square at its
# (16, 16) covers raster x 216 to 223 on row 116.
result 1 | jq -e '. == ["102030" * 4 + "00ff00" * 16 + "ff0000" * 8 + "00ff00" * 4]' >/dev/null ||
    fail "frame_read across the pane's left edge and the sprite: $(result 1)"
# The picture goes on past x 360 and y 220, where the clip ends the pane.
result 2 | jq -e '. == ["00ff00" * 20 + "405060" * 20]' >/dev/null ||
    fail "frame_read across the pane's right edge: $(result 2)"
# The picture is blue from its line 100, raster row 200.
result 3 | jq -e '. == ["0000ff" * 2, "0000ff" * 2, "405060" * 2, "405060" * 2]' >/dev/null ||
    fail "frame_read across the pane's bottom edge: $(result 3)"
echo "surface pane: child isolation, damage, upload, clipping and publication passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
