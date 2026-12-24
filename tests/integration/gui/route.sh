#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: route.sh MCP KERNEL.c32n DISK-TOOL GUI-IMG
# The command line's Backspace and the pointer's routing (system/gui/route.HC and cmdline.HC, GUI
# plan G2 Task 3) on the real kernel through MCP: splitx, Backspace and Return runs split; a left
# click in a pane focuses it and typing reaches it; and a click on a frame-bar button shows that
# frame. menus.py clicks the Run box, which is V2's command line.
set -eu

mcp=$1
kernel=$2
disk_tool=$3
gui_img=$4
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"gui-route-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'

# shellcheck source=tests/integration/gui/gui.sh
. "$(dirname "$0")/gui.sh"
# shellcheck source=tests/integration/gui/events.sh
. "$(dirname "$0")/events.sh"

# Backspace, then the pointer. splitx, Backspace and Return is split. A click in pane 0 focuses
# it and typing reaches it, and a click on MAIN's frame-bar button (column 3) shows MAIN.
start pointer
call console_send "{\"id\":1,\"events\":[$F10,$(chars splitx),117440520,117440522]}"
clocks "$STEP_CLOCKS"
text_read 0 0 128 1
edited=$n
send 1 "$(motion 100 300)" "$LEFT_DOWN" "$LEFT_UP"
type_gui "ls /SYS"
clocks "$STEP_CLOCKS"
cells 3
clicked=$n
cmdline "frame TOOLS"
send 1 "$(motion 24 8)" "$LEFT_DOWN" "$LEFT_UP"
clocks "$STEP_CLOCKS"
cells 1
log=$n
finish "$gui_img"

has_line "$log" 'GUI open 1 4 /BIN/SHELL'
result "$edited" | jq -e '.lines[0] | test("not found") | not' >/dev/null ||
    fail "Backspace did not edit the command line: $(result "$edited" | jq -c .lines)"
has_line "$clicked" '/> ls /SYS'
result "$log" | jq -e '.lines | map(select(startswith("GUI focus"))) ==
    ["GUI focus 0", "GUI focus 1", "GUI focus 0", "GUI focus 2", "GUI focus 0"]' \
    >/dev/null || fail "focus changes: $(result "$log" | jq -c .lines)"
result "$log" | jq -e '.lines | map(select(startswith("GUI frame"))) ==
    ["GUI frame MAIN", "GUI frame TOOLS", "GUI frame MAIN"]' >/dev/null ||
    fail "frame switches: $(result "$log" | jq -c .lines)"
echo "gui route: Backspace, a click in a pane and a frame-bar button passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
