#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: text_pane.sh MCP KERNEL.c32n DISK-TOOL GUI-IMG
# Text panes and the cell renderer (system/gui/text_pane.HC, GUI plan G2 Task 2) on the real kernel
# through MCP. At boot the GUI has one full-area MAIN pane running /BIN/SHELL (ruling R6): a title
# strip on row 1 and a console of 128 x 46 cells on rows 2 to 47, which console_list finds as the
# GUI's console 3. V2 has no glyph plane, so the cells are read back from the raster (cell_text.py).
# In Friendly, /BIN/LS -1 /BIN typed into that console shows exactly as console_cells reads it, in
# the theme's textmap colours, with the cursor cell in the cursor colour and the first cell's pixels
# the font's A, whose left column shows the pane's border (Task 6), the title colour. In Workstation,
# /BIN/TST/FLOOD floods the pane for 300 frames (Review Focus 1): afterwards the screen matches the
# console, whose last number line is FLOOD's last, and FLOOD's blue-on-black lines, white on white
# after the textmap, are drawn black on white by the contrast rule. FLOOD 300 1 prints a line a
# frame, so each draw finds a scroll of a row or two and turns the shadow (the path between no scroll
# and a whole new screen): in the full-area pane and in an 81 x 20 pane (BENCH=81x20), whose odd
# width starts every other row on a half word, the screen ends equal to the console, with 300 as the
# last number and the cursor's colour in one cell only, the cursor's.
set -eu

mcp=$1
kernel=$2
disk_tool=$3
gui_img=$4
font=$(dirname "$0")/../../../assets/font8x16.txt
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"gui-text-pane-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'

FLOOD_CLOCKS=50000000 # about 190 frames; FLOOD floods for 300 (5 s, 80 M edges)
PACED_CLOCKS=100000000 # FLOOD 300 1: 300 frames, 80 M edges, and the prompt

# shellcheck source=tests/integration/gui/gui.sh
. "$(dirname "$0")/gui.sh"

PANE=3 # the GUI's second console, after the rescue SHELL's console 2

# pane_reads: queues a text_read of the pane's 46 console rows and leaves it in $n.
pane_reads() {
    text_read 0 2 128 46
}

# lines N: the lines of text_read N as one JSON array.
lines() {
    result "$1" | jq -c .lines
}

# same N LINES: console_cells call N's lines equal the screen's, LINES from lines.
same() {
    result "$1" | jq -e --argjson shown "$2" '.lines == $shown' >/dev/null ||
        fail "the pane differs from the console: $2 vs $(result "$1" | jq -c .lines)"
}

# the_pane N: console_list call N lists console 3 as a text console of 128 x 46 that the GUI, the
# owner of the rescue console 2, made.
the_pane() {
    result "$1" | jq -e --argjson id "$PANE" '
        (.consoles | map(select(.id == 2))[0].owner) as $gui |
        .consoles | map(select(.id == $id))[0] |
        .kind == "text" and .owner == $gui and .w == 128 and .h == 46
    ' >/dev/null || fail "console_list has no GUI pane console $PANE: $(result "$1")"
}

# glyph_bits CODE FG BG: the font's glyph CODE (two hex digits) as 16 rows of 8 RGB pixels.
glyph_bits() {
    awk -v code="$1" -v fg="$2" -v bg="$3" '
        $0 == code { on = 1; next }
        on && n < 16 {
            row = ""
            for (i = 1; i <= 8; i++) row = row (substr($0, i, 1) == "#" ? fg : bg)
            print row
            n++
        }' "$font"
}

# Friendly: LS in the pane, the colours, the cursor and the first cell's pixels.
start friendly
call console_list
call console_send "{\"id\":$PANE,\"text\":\"/BIN/LS -1 /BIN\\n\"}"
clocks "$STEP_CLOCKS"
call console_cells "{\"id\":$PANE}"
call console_list
call frame_read '{"x":0,"y":32,"w":8,"h":16}'
call console_cells '{"id":1}'
pane_reads
pane=$n
text_read 0 1 120 1
title=$n
finish "$gui_img"

the_pane 1
has_line 6 "GUI open 0 $PANE /BIN/SHELL"
[ "$(lines "$title")" = '[" /BIN/SHELL"]' ] || fail "pane title: $(lines "$title")"
same 3 "$(lines "$pane")"
result 3 | jq -e '(.lines[0] | startswith("AEVUM shell")) and
    (.lines | index("/> /BIN/LS -1 /BIN") != null) and (.lines | index("GUI") != null)' >/dev/null ||
    fail "the pane's console shows no listing: $(result 3 | jq -c .lines)"
# Friendly's textmap gives attribute 07 foreground 6 on background 1; the cursor cell is background
# 8, the cursor role.
cursor=$(result 4 | jq -c --argjson id "$PANE" '
    .consoles | map(select(.id == $id))[0] | [.cursor_x, .cursor_y]')
result "$pane" | jq -e --argjson at "$cursor" '
    . as $shown | .paper[$at[1]][$at[0]] == 8 and
    all(range(0; 46) as $y | range(0; 128) as $x | select([$x, $y] != $at) |
        [$shown.ink[$y][$x], $shown.paper[$y][$x]]; (.[0] == 6 or .[0] == null) and .[1] == 1)
' >/dev/null || fail "pane colours or the cursor at $cursor are wrong"
glyph_bits 41 c2c3c7 1d2b53 | sed 's/^....../c2c3c7/' |
    jq -R -s -c 'split("\n") | map(select(. != ""))' >"$scratch/c.json"
result 5 | jq -e --slurpfile want "$scratch/c.json" '.rows == $want[0]' >/dev/null ||
    fail "the first cell is not the font's A: $(result 5 | jq -c .rows)"

# Workstation: FLOOD for 300 frames. Midway the pane shows its numbers; at the end the pane and
# the console agree and FLOOD's last number is the line before the prompt.
gui_disk work WORK
start work
call console_send "{\"id\":$PANE,\"text\":\"/BIN/TST/FLOOD 300\\n\"}"
clocks "$FLOOD_CLOCKS"
pane_reads
midway=$n
clocks "$FLOOD_CLOCKS"
clocks "$FLOOD_CLOCKS"
call console_cells "{\"id\":$PANE}"
console=$calls
pane_reads
pane=$n
call console_list
finish "$scratch/work.img"

the_pane "$calls"
lines "$midway" | jq -e 'map(select(test("^[0-9]+$"))) | length > 20' >/dev/null ||
    fail "midway through FLOOD the pane shows no numbers: $(lines "$midway")"
same "$console" "$(lines "$pane")"
result "$console" | jq -e '
    (.lines | map(select(. != ""))) as $l |
    ($l[-1] | startswith("/>")) and ($l[-2] | test("^[0-9]+$")) and ($l[-2] | tonumber) > 46
' >/dev/null || fail "the pane does not end with FLOOD's last number: $(result "$console" | jq -c .lines)"
# FLOOD's lines: attribute 01, foreground 15 on background 15 after Workstation's textmap, drawn
# black, palette 0, on white, palette 15.
result "$pane" | jq -e '
    . as $shown | [range(0; .lines | length) | select($shown.lines[.] | test("^[0-9]+$"))] as $numbers |
    ($numbers | length) > 20 and
    all($numbers[] as $y | $shown.ink[$y][0], $shown.paper[$y][0] - 15; . == 0)
' >/dev/null || fail "FLOOD's lines are not black on white in Workstation"

# paced_end N LINES: console_cells call N, equal to LINES, ends with 300 and the prompt.
paced_end() {
    same "$1" "$2"
    result "$1" | jq -e '(.lines | map(select(. != ""))) as $l | $l[-2:] == ["300", "/>"]' \
        >/dev/null ||
        fail "FLOOD 300 1 does not end with 300 and the prompt: $(result "$1" | jq -c .lines)"
}

# only_cursor N CURSOR W H: in the pane of W x H cells that text_read N holds, background 8,
# Friendly's cursor, is in the cell at CURSOR ([x, y]) and in no other, and every other cell, the last
# column's included, has background 1, Friendly's textmap for black. The border crosses only the edge
# cells: scrolling must not carry it up into the interior.
only_cursor() {
    result "$1" | jq -e --argjson at "$2" --argjson w "$3" --argjson h "$4" '
        . as $shown | [range(0; $h) as $y | range(0; $w) as $x | [$x, $y]] as $cells |
        [$cells[] | select($shown.paper[.[1]][.[0]] == 8)] == [$at] and
        all($cells[] | select(. != $at); $shown.paper[.[1]][.[0]] == 1) and
        all($cells[] | select(.[0] > 0 and .[0] < $w - 1 and .[1] < $h - 1); $shown.edge[.[1]][.[0]] | not)
    ' >/dev/null || fail "the cursor at $2, paper colour or the pane's edge is wrong"
}

# cursor_of N: console 3's cursor as [x, y] in console_list call N.
cursor_of() {
    result "$1" | jq -c --argjson id "$PANE" '.consoles | map(select(.id == $id))[0] |
        [.cursor_x, .cursor_y]'
}

# A line a frame in the full-area pane (Friendly).
start paced
call console_send "{\"id\":$PANE,\"text\":\"/BIN/TST/FLOOD 300 1\\n\"}"
clocks "$PACED_CLOCKS"
call console_cells "{\"id\":$PANE}"
call console_list
pane_reads
finish "$gui_img"

paced_end 2 "$(lines "$n")"
only_cursor "$n" "$(cursor_of 3)" 128 46

# A line a frame in an 81 x 20 pane: its console is console 3 too, and its cells are the rectangle of
# 81 columns from (0, 2).
gui_disk odd FRIENDLY 81x20
start odd
call console_send "{\"id\":$PANE,\"text\":\"/BIN/TST/FLOOD 300 1\\n\"}"
clocks "$PACED_CLOCKS"
call console_cells "{\"id\":$PANE}"
call console_list
text_read 0 2 88 20
pane=$n
text_read 0 1 88 1
title=$n
finish "$scratch/odd.img"

result 2 | jq -e '.w == 81 and .h == 20' >/dev/null ||
    fail "the odd pane's console: $(result 2 | jq -c '[.w, .h]')"
paced_end 2 "$(lines "$pane")"
only_cursor "$pane" "$(cursor_of 3)" 81 20
# Columns 81 to 87, beside the pane, are blank desktop, index 5, which the pane never wrote.
result "$pane" | jq -e 'all(.paper[][81:][]; . == 5) and all(.ink[][81:][]; . == null)' >/dev/null ||
    fail "the odd pane wrote past its 81 columns: $(result "$pane" | jq -c '[.paper[][81:]]')"
# BENCH forces several complete repaints. Keep the title and the live-end slider.
lines "$title" | jq -e '.[0] | startswith(" /BIN/SHELL" + (" " * 57) + "<░░░░░░░|> ")' >/dev/null ||
    fail "the odd pane lost its title on repaint: $(lines "$title")"
echo "gui text pane: LS in the pane, colours, the cursor, the font, FLOOD and a line a frame passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
