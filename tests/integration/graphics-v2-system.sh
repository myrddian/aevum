#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: graphics-v2-system.sh MCP KERNEL.c32n DISK-TOOL SYSTEM-V2-IMG GUI2
# The native CORE compositor on a Graphics V2 machine with the oracle sizes.
# SYSTEM-V2-IMG boots /BIN/GUI with THEME=FRIENDLY. consoles_v2: console 1 logs the
# theme and the rescue SHELL on console 2 lists /HOME/USER. gui_v2: the GUI's frame bar is
# drawn, MAIN's text pane runs /BIN/SHELL and shows a command's output, and the presents publish
# (FRAME_PUBLISHED advances). lend_v2: COPBLIT2, the demo on LIBG2, run from the GUI's command
# line, borrows the GUI's screen and gives it back when it ends.
set -eu

mcp=$1
kernel=$2
disk_tool=$3
system_img=$4
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

"$disk_tool" "$system_img" get /BIN/GUI "$scratch/GUI"
cmp "$scratch/GUI" "$5"

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"graphics-v2-system-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
GRAPHICS_ARGS='--graphics v2'
PANE=3 # MAIN's text pane, the GUI's console after the rescue SHELL's console 2

gui_tests=$(dirname "$0")/gui
# shellcheck source=tests/integration/gui/gui.sh
. "$gui_tests/gui.sh"
# shellcheck source=tests/integration/gui/events.sh
. "$gui_tests/events.sh"

gui_img=$scratch/base.img
cp "$system_img" "$gui_img"
gui_disk friendly FRIENDLY

published() {
    result "$1" | jq -r '.v2.frame_published'
}

start system
call console_cells '{"id":1}'
call console_send '{"id":2,"text":"ls -1 /HOME/USER\n"}'
clocks "$STEP_CLOCKS"
call console_cells '{"id":2}'
call video_inspect
call frame_read '{"x":0,"y":0,"w":1,"h":1,"layer":"raster"}'
call console_send '{"id":3,"text":"ls -1 /SYS\n"}'
clocks $((STEP_CLOCKS * 5))
call console_cells '{"id":3}'
call video_inspect
finish "$scratch/friendly.img"

has_line 1 'GUI theme FRIENDLY'
result 3 | jq -e '.lines | index("BIN/") != null' >/dev/null ||
    fail "consoles_v2: the rescue SHELL lists no /HOME/USER/BIN: $(result 3 | jq -c .lines)"
echo "graphics v2 system: consoles_v2 passed"
result 4 | jq -e '.device == 2' >/dev/null || fail "gui_v2: not a V2 machine: $(result 4)"
result 5 | jq -e '.rows == ["44"]' >/dev/null || fail "gui_v2: frame bar raster: $(result 5)"
result 7 | jq -e '.lines | index("THEMES/") != null' >/dev/null ||
    fail "gui_v2: MAIN's shell shows no ls output: $(result 7 | jq -c .lines)"
[ "$(published 4)" -ge 1 ] && [ "$(published 8)" -ge "$(published 4)" ] ||
    fail "gui_v2: no present published: $(published 4) then $(published 8)"
echo "graphics v2 system: gui_v2 passed"

# lend_v2: COPBLIT2, the copper-blitter demo on LIBG2 (Task 16), borrows the GUI's screen
# (task 5: GUI 2, rescue SHELL 3, MAIN's SHELL 4) and its stage shows: sky 01, a spark 03, the
# stage line 02 and the shadow 04 at fixed places. q ends it, and the GUI's own picture returns.
points() {
    first_point=$((calls + 1))
    for at in "0 0" "23 27" "0 152" "320 429"; do
        # shellcheck disable=SC2086
        set -- $at
        call frame_read "{\"x\":$1,\"y\":$2,\"w\":1,\"h\":1,\"layer\":\"raster\"}"
    done
}
samples() {
    jq -r -s --argjson from "$1" 'map(select(.id >= 2000 + $from and .id < 2004 + $from)) |
        sort_by(.id) | map(.result.structuredContent.rows | join("")) | join(" ")' "$out"
}
STAGE="01 03 02 04"
start lend
cmdline "/DEMO/COPBLIT2"
clocks 60000000
points
lent=$first_point
call console_send '{"id":4,"text":"q"}'
clocks 60000000
points
back=$first_point
call console_cells '{"id":1}'
log=$calls
finish "$scratch/friendly.img"
[ "$(samples "$lent")" = "$STAGE" ] || fail "lend_v2: COPBLIT2's stage when lent: $(samples "$lent")"
[ "$(samples "$back")" != "$STAGE" ] || fail "lend_v2: COPBLIT2's end did not bring the GUI back"
result "$log" | jq -e '.lines | map(select(test("^GUI (lent|held|resume|returned|lost) "))) ==
    ["GUI lent 5", "GUI returned 5"]' >/dev/null ||
    fail "lend_v2: the GUI's log: $(result "$log" | jq -c .lines)"
echo "graphics v2 system: lend_v2 passed"
