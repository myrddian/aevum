#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: fullscreen.sh MCP KERNEL.c32n DISK-TOOL GUI-IMG
# Full-screen programs (system/gui/fullscreen.HC, GUI plan G2 Task 5, ADR 0028 Amendment 1) on the
# real kernel through MCP. /DEMO/GFXPANEL opens LIBGFX DEFAULT on a text console, which is
# buffered 1024 x 768, so run from the command line it borrows the GUI's screen:
# - the GUI logs GUI lent T and the screen shows GFXPANEL's panel;
# - V2 cannot hold a borrower (GraphicsLend is refused), so Ctrl+Alt+F12 leaves GFXPANEL running with
#   the screen;
# - q ends GFXPANEL, which brings the GUI back with every pane redrawn;
# - a GFXPANEL killed from the rescue SHELL on console 2 (ruling R1) gives the screen back too, and
#   typing reaches the panes again;
# - a divider drag whose release came while lent does not stick after the screen comes back.
# Task ids are handed out in turn, so GFXPANEL is the next task after boot (task_ids), which the first
# GUI lent line confirms.
set -eu

mcp=$1
kernel=$2
disk_tool=$3
gui_img=$4
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"gui-fullscreen-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'

LEND_CLOCKS=60000000   # loading GFXPANEL with LIBGFX, the borrow and its first present
END_CLOCKS=60000000   # loading GFXPANEL with LIBGFX, the borrow and its first present
HOLD_CLOCKS=30000000   # the hold's save of both pages, about 8.1 M edges, and the GUI's redraw
RESUME_CLOCKS=30000000 # the restore, about 8.1 M edges
END_CLOCKS=30000000    # GFXPANEL's end and the GUI's redraw
KEY_CLOCKS=5000000     # a console key and the switch it asks for
PANEL=3282b8           # GFXPANEL's panel colour at (330, 300)
LCTRL=224
LALT=226
F12=69

# shellcheck source=tests/integration/gui/gui.sh
. "$(dirname "$0")/gui.sh"
# shellcheck source=tests/integration/gui/events.sh
. "$(dirname "$0")/events.sh"

# console_key SCANCODE: Ctrl+Alt+SCANCODE pressed and released as raw input, which the kernel
# takes before any console, then a few frames.
console_key() {
    for code in "$LCTRL" "$LALT" "$1"; do
        push $((0x01010000 | code))
    done
    for code in "$1" "$LALT" "$LCTRL"; do
        push $((0x01000000 | code))
    done
    clocks "$KEY_CLOCKS"
}

# panel: queues a frame_read of one pixel inside GFXPANEL's panel and leaves its call in $n.
panel() {
    call frame_read '{"x":330,"y":300,"w":1,"h":1}'
    n=$calls
}

is_panel() {
    [ "$(result "$1" | jq -r '.rows[0]')" = "$PANEL" ] || fail "$2: $(result "$1" | jq -c .rows)"
}
not_panel() {
    [ "$(result "$1" | jq -r '.rows[0]')" != "$PANEL" ] || fail "$2"
}

# loans N: console_cells call N, the GUI's log, holds one loan of GFXPANEL and its return.
loans() {
    result "$1" | jq -e --arg task "$panel_task" '
        (.lines | map(select(test("^GUI (lent|held|resume|returned|lost) ")))) ==
        (["GUI lent ", "GUI returned "] | map(. + $task))' >/dev/null ||
        fail "a loan and its end: $(result "$1" | jq -c .lines)"
}

# Lend, the hold key and the end.
task_ids "$gui_img"
panel_task=$next_task
start lend
cmdline gfxpanel
clocks "$LEND_CLOCKS"
panel
lent=$n
console_key "$F12"
clocks "$END_CLOCKS"
panel
kept=$n
call task_list
tasks=$calls
call console_send '{"id":4,"text":"q"}'
clocks "$END_CLOCKS"
panel
ended=$n
text_read 0 1 120 1
titles=$n
cells 1
log=$n
finish "$gui_img"

is_panel "$lent" "GFXPANEL's panel is not on the screen once lent"
is_panel "$kept" "the hold key took the screen from GFXPANEL"
result "$tasks" | jq -e --argjson task "$panel_task" '
    .tasks | map(select(.id == $task))[0].state | . != null and . != "held"' >/dev/null ||
    fail "GFXPANEL is held: $(result "$tasks" | jq -c .tasks)"
loans "$log"
not_panel "$ended" "GFXPANEL's end did not bring the GUI back"
result "$titles" | jq -e '.lines[0] | test("^ /BIN/SHELL .* /DEMO/GFXPANEL  done 0( |$)"; "i")' >/dev/null ||
    fail "the panes were not redrawn: $(result "$titles" | jq -c .lines)"

# Kill GFXPANEL from the rescue SHELL while it has the screen. F11 then typing into pane 0 reaches
# its SHELL.
start rescue
cmdline gfxpanel
clocks "$LEND_CLOCKS"
panel
lent=$n
call console_send "{\"id\":2,\"text\":\"kill $panel_task\\n\"}"
clocks "$END_CLOCKS"
panel
back=$n
cells 2
rescue=$n
send 1 "$F11"
type_gui "ls /SYS"
clocks "$STEP_CLOCKS"
cells 3
typed=$n
call task_list
tasks=$calls
cells 1
log=$n
finish "$gui_img"

has_line "$rescue" "/> kill $panel_task"
is_panel "$lent" "GFXPANEL's panel is not on the screen before the kill"
not_panel "$back" "killing GFXPANEL did not bring the GUI back"
loans "$log"
result "$tasks" | jq -e --argjson task "$panel_task" '.tasks | map(select(.id == $task)) == []' >/dev/null ||
    fail "the rescue SHELL did not end GFXPANEL: $(result "$tasks" | jq -c .tasks)"
has_line "$typed" '/> ls /SYS'

# A drag across a lend. split makes the divider at x = 512; a left press on it starts a drag, and
# F10 and gfxpanel then run it from the Run box, which a press after F10 would close.
# The release comes while lent and is dropped.
# After q ends GFXPANEL, a move to x = 300 must not resize pane 0's console (console 3).
start drag
cmdline split
call console_list
before=$calls
call console_send "{\"id\":1,\"events\":[$(motion 512 300),$LEFT_DOWN,$F10,$(chars gfxpanel),117440522]}"
clocks "$LEND_CLOCKS"
send 1 "$LEFT_UP"
call console_send '{"id":5,"text":"q"}'
clocks "$END_CLOCKS"
send 1 "$(motion 300 300)"
clocks "$STEP_CLOCKS"
call console_list
after=$calls
cells 1
log=$n
finish "$gui_img"

has_line "$log" "GUI returned $((panel_task + 1))"
columns() {
    result "$1" | jq -c '.consoles | map(select(.id == 3))[0] | [.w, .h]'
}
[ "$(columns "$after")" = "$(columns "$before")" ] ||
    fail "a drag stuck across the lend resized pane 0: $(columns "$before") then $(columns "$after")"

echo "gui fullscreen: a loan, the hold key, the end, a kill while lent and a drag across a loan passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
