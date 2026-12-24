#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: graphics_claim_v2.sh MCP KERNEL.c32n SYSTEM-IMG
# The kernel's graphics claim on a Graphics V2 machine (peripherals v14 §Stopping): a claim's
# end writes no retired V1 register, so no task traps and the kernel runs on. Lending the screen
# is refused, since V2 cannot save what it shows. /BIN/TST/V2CLAIM (tests/kernel/programs/v2claim.c) sets
# GFX_CONTROL to 2 after each claim; the release that follows leaves it 1, STOP set and ONCE clear.
set -eu

mcp=$1
kernel=$2
system_img=$3
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"graphics-claim-v2-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=10000000
GRAPHICS_ARGS='--graphics v2'

# shellcheck source=tests/integration/kernel/session.sh
. "$(dirname "$0")/session.sh"

v2_state() {
    jq -s -c "map(select(.id == 2000 + $1))[0].result.structuredContent | {device, v2}" "$out"
}

# A claim's end: the program exits holding the screen, twice, so the second claim proves the
# first was released and the shell runs on.
start claim
cmd 'run /BIN/TST/V2CLAIM'
cmd 'run /BIN/TST/V2CLAIM'
call video_inspect
finish
expect_lines 2 '/> run /BIN/TST/V2CLAIM' '/>' 'V2CLAIM claim 0 control 2' 'exit 0'
jq -e -s 'map(select(.id == 2001))[0].result.structuredContent |
    .device == 2 and .v2.control == 1' "$out" >/dev/null ||
    fail "video state after a claim's end: $(v2_state 1)"
echo "graphics claim v2: a claim's end released the screen"

start refused
cmd 'run /BIN/TST/V2CLAIM lend'
finish
expect_lines 1 '/> run /BIN/TST/V2CLAIM lend' 'V2CLAIM lend -4' 'V2CLAIM claim 0 control 2'
echo "graphics claim v2: lending the screen is refused"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
