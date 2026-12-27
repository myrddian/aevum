#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: themes.sh MCP KERNEL.c32n DISK-TOOL GUI-IMG
# Switching themes, Friendly's icons and pane borders (system/gui/look.HC, icons.HC, border.HC,
# GUI plan G2 Task 6) on the real kernel through MCP:
# - theme WORK then theme FRIENDLY, given live: palette entries 0 to 15 equal each file's palette
#   (PAINTER S paints them as 16 stripes in a 64 x 16 pixel pane, the right half of MAIN, whose
#   body starts at (512, 32)), each switch logs GUI theme NAME, pane 0's title icon at (496, 16) is
#   Friendly's icon.shell at 2x, black on title, and pane 0's border is the theme's: a light
#   grey line with rounded corners in Friendly, a black line with square ones in Workstation;
# - a live switch keeps the panes' console cells and recolours what the screen shows of them by the
#   textmap;
# - GUI_THEME_GET gives the toolkit roles: black and white only in Workstation, the workstation
#   colours in Friendly, and a new stamp for each switch;
# - theme NOSUCH given live keeps the current theme and reports it (Review Focus 4, ruling R5);
# - a missing theme file at boot (THEME=NOSUCH) falls back to the Workstation colours and logs the
#   problem (Review Focus 4, ruling R5);
# - labels: both show a pane title as written: Friendly's art turns its labels=upper off
#   (system/gui/workstation.HC);
# - nothing else changes: the same keys, commands and history give the same console cells in both.
set -eu

mcp=$1
kernel=$2
disk_tool=$3
gui_img=$4
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"gui-themes-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'

LOAD_CLOCKS=60000000 # loading a program linked with LIBGFX, and its first frames
DONE_CLOCKS=20000000 # a pane's program ending and PaneCheck, once a second, seeing it
UP=$((0x01010052))
THEMES=$(dirname "$0")/../../../system/themes

# shellcheck source=tests/integration/gui/gui.sh
. "$(dirname "$0")/gui.sh"
# shellcheck source=tests/integration/gui/events.sh
. "$(dirname "$0")/events.sh"

# palette_of NAME: /SYS/THEMES/NAME.THM's palette words, one a line, in lower case.
palette_of() {
    sed -n 's/^palette=//p' "$THEMES/$1.THM" | tr ' ' '\n' | tr 'A-F' 'a-f' | grep .
}

# swatch: queues a frame_read of the PAINTER S stripes and leaves its call in $n.
swatch() {
    call frame_read '{"x":512,"y":40,"w":64,"h":1}'
    n=$calls
}

# palette_is N NAME: frame_read call N, a swatch, shows NAME.THM's palette entries 0 to 15.
palette_is() {
    pixels "$1" 6 | awk 'NR % 4 == 1' >"$scratch/swatch.txt"
    palette_of "$2" | cmp -s - "$scratch/swatch.txt" ||
        fail "palette entries 0 to 15 are not $2's: $(tr '\n' ' ' <"$scratch/swatch.txt")"
}

# icon_rows NAME FG BG: icon.NAME of FRIENDLY.THM at 2x, 16 rows of 16 pixels, FG on BG.
icon_rows() {
    sed -n "s/^icon\\.$1=//p" "$THEMES/FRIENDLY.THM" | tr ' ' '\n' | awk -v fg="$2" -v bg="$3" '
        NF {
            row = ""
            for (i = 1; i <= 8; i++) {
                p = substr($0, i, 1) == "#" ? fg : bg
                row = row p p
            }
            print row
            print row
        }'
}

# at X Y: queues a composed 1 x 1 frame_read and leaves its call in $n.
at() {
    call frame_read "{\"x\":$1,\"y\":$2,\"w\":1,\"h\":1}"
    n=$calls
}

# is N VALUE: frame_read call N's one pixel is VALUE.
is() {
    [ "$(result "$1" | jq -r '.rows[0]')" = "$2" ] || fail "frame_read $1 is $(result "$1" | jq -c .rows), not $2"
}

# borders: queues reads of pane 0's border, the left half of the pane area: its right edge at
# (511, 100), the bottom edge at (100, 767), and its bottom left corner (0, 767) and (1, 766).
# Leaves the first call in $n.
borders() {
    at 511 100
    at 100 767
    at 0 767
    at 1 766
    n=$((n - 3))
}

# Live switching, from Friendly at boot.
start switch
cmdline "pixels 64 16 /BIN/TST/PAINTER S"
clocks "$LOAD_CLOCKS"
swatch
friendly_boot=$n
cmdline "theme WORK"
swatch
work=$n
borders
work_borders=$n
cmdline "theme FRIENDLY"
swatch
friendly=$n
call frame_read '{"x":496,"y":16,"w":16,"h":16}'
icon=$calls
borders
friendly_borders=$n
cmdline "theme NOSUCH"
swatch
kept=$n
call frame_read '{"x":496,"y":16,"w":16,"h":16}'
kept_icon=$calls
text_read 0 0 128 1
message=$n
cells 1
log=$n
finish "$gui_img"

palette_is "$friendly_boot" FRIENDLY
palette_is "$work" WORK
palette_is "$friendly" FRIENDLY
palette_is "$kept" FRIENDLY
result "$log" | jq -e '.lines | map(select(startswith("GUI theme"))) ==
    ["GUI theme FRIENDLY", "GUI theme WORK", "GUI theme FRIENDLY", "GUI theme error NOSUCH.THM:0"]' \
    >/dev/null || fail "theme switches: $(result "$log" | jq -c .lines)"
# The pixel pane has the focus, so pane 0's title is plain: black, which ArtOpen puts in title_text's
# place (system/gui/workstation.HC), on title (6, c2c3c7).
icon_rows shell 000000 c2c3c7 >"$scratch/icon.txt"
[ "$(wc -l <"$scratch/icon.txt")" -eq 16 ] || fail "FRIENDLY.THM has no 8-row icon.shell"
result "$icon" | jq -r '.rows[]' | cmp -s - "$scratch/icon.txt" ||
    fail "pane 0's title icon is not icon.shell at 2x: $(result "$icon" | jq -c .rows)"
result "$kept_icon" | jq -r '.rows[]' | cmp -s - "$scratch/icon.txt" ||
    fail "theme NOSUCH changed pane 0's title icon: $(result "$kept_icon" | jq -c .rows)"
bar_says "$message" 'cannot load theme: NOSUCH'
# Workstation: black 1-pixel rules, square corners. Friendly: the title colour, c2c3c7, rounded,
# so the corner pixel is the desktop, 5f574f, and the one inside it the border.
is "$work_borders" 000000
is $((work_borders + 1)) 000000
is $((work_borders + 2)) 000000
is $((friendly_borders)) c2c3c7
is $((friendly_borders + 1)) c2c3c7
is $((friendly_borders + 2)) 5f574f
is $((friendly_borders + 3)) c2c3c7

# A live switch with pane content on screen. LS's listing in pane 0 (console 3) stays as it was
# through theme WORK and theme FRIENDLY, while its cells take each theme's textmap colours for
# attribute 07 (Friendly 6 on 1, Workstation 0 on 15).
# live_reads: queues console_cells 3 and a text_read of the pane's first console row and of the frame
# bar, and leaves them in $n, $row and $bar.
live_reads() {
    text_read 0 2 16 1
    row=$n
    text_read 0 0 16 1
    bar=$n
    cells 3
}

# live_is ROW FG BG BAR: text_read ROW shows cell 1 of the pane's first row in FG on BG, and text_read
# BAR names the frame.
live_is() {
    result "$1" | jq -e --argjson fg "$2" --argjson bg "$3" '.ink[0][1] == $fg and .paper[0][1] == $bg' \
        >/dev/null || fail "pane cells are not $2 on $3: $(result "$1" | jq -c '[.ink, .paper]')"
    has_line "$4" '  MAIN'
}

start live
type_gui "ls /SYS"
clocks "$STEP_CLOCKS"
live_reads
before=$n
before_row=$row
before_bar=$bar
cmdline "theme WORK"
live_reads
as_work=$n
as_work_row=$row
as_work_bar=$bar
cmdline "theme FRIENDLY"
live_reads
back=$n
back_row=$row
back_bar=$bar
finish "$gui_img"

result "$before" | jq -e '.lines | index("/> ls /SYS") != null' >/dev/null ||
    fail "pane 0 shows no listing: $(result "$before" | jq -c .lines)"
for n in "$as_work" "$back"; do
    [ "$(result "$n" | jq -c .lines)" = "$(result "$before" | jq -c .lines)" ] ||
        fail "the switch changed console 3: $(result "$n" | jq -c .lines)"
done
live_is "$before_row" 6 1 "$before_bar"
live_is "$as_work_row" 0 15 "$as_work_bar"
live_is "$back_row" 6 1 "$back_bar"

# Toolkit roles over gui.v1: THEMEGET asks with GUI_THEME_GET after theme WORK and after theme
# FRIENDLY and prints THEME TAG, the 16 role bytes in role order and stamp N. Workstation's roles
# are only black (0) and white (15); Friendly's map onto the workstation colours from 64. Each
# switch gives a new stamp.
ROLE_NAMES='ink face light dark bar chip pane pane_ink select select_ink status status_ink error go stop accent'

# roles TAG: the console 3 line THEMEGET printed for TAG, as role.NAME=INDEX words and stamp=N.
roles() {
    result "$roles_cells" | jq -r --arg tag "THEME $1 " '.lines[] | select(startswith($tag))' |
        awk -v names="$ROLE_NAMES" '{
            split(names, name, " ")
            for (i = 1; i <= 16; i++) printf "role.%s=%s ", name[i], $(i + 2)
            printf "stamp=%s\n", $20
        }'
}

start roles
cmdline "theme WORK"
type_gui "/BIN/TST/THEMEGET W"
clocks "$LOAD_CLOCKS"
cmdline "theme FRIENDLY"
type_gui "/BIN/TST/THEMEGET F"
clocks "$LOAD_CLOCKS"
cells 3
roles_cells=$n
finish "$gui_img"

work_roles=$(roles W)
friendly_roles=$(roles F)
[ -n "$work_roles" ] && [ -n "$friendly_roles" ] ||
    fail "THEMEGET printed no roles: $(result "$roles_cells" | jq -c .lines)"
for word in $(printf '%s\n' "$work_roles" | tr ' ' '\n' | grep '^role\.'); do
    case ${word#*=} in
    0 | 15) ;;
    *) fail "Workstation's $word is not black or white: $work_roles" ;;
    esac
done
for word in role.face=75 role.light=76 role.dark=74 role.bar=68 role.chip=69 role.ink=64 role.pane=1 \
    role.pane_ink=6 role.status=65 role.status_ink=69 role.error=2 role.select=75 role.select_ink=64; do
    printf '%s\n' "$friendly_roles" | tr ' ' '\n' | grep -qx "$word" ||
        fail "Friendly's roles lack $word: $friendly_roles"
done
[ "${work_roles##*stamp=}" != "${friendly_roles##*stamp=}" ] ||
    fail "theme FRIENDLY kept the stamp: $work_roles / $friendly_roles"

# A missing theme file at boot: Workstation colours, and the problem logged.
gui_disk nosuch NOSUCH
start nosuch
cells 1
chrome_reads
finish "$scratch/nosuch.img"

has_line 1 'GUI theme error NOSUCH.THM:0'
has_line 1 'GUI theme WORK'
only 2 2 00 0f
only 3 6 000000 ffffff
only 4 2 00 0f
only 5 6 000000 ffffff
only 6 2 00 0f

# same_script NAME DISK: keys typed into pane 0, a command typed as written in lower case, which
# opens pane 1 (console 4), and history's Up running it again in pane 2 (console 5). Leaves the
# console_cells calls for consoles 3, 4 and 5 in $first and the title strip of pane 1 in $title.
same_script() {
    start "$1"
    type_gui "ls /SYS"
    clocks "$STEP_CLOCKS"
    cmdline "/bin/ls /SYS"
    call console_send "{\"id\":1,\"events\":[$F10,$UP,117440522]}"
    clocks "$DONE_CLOCKS"
    cells 3
    first=$n
    cells 4
    cells 5
    text_read 64 1 64 1
    title=$n
    finish "$2"
}

same_script labels_friendly "$gui_img"
for i in 0 1 2; do
    result $((first + i)) | jq -c .lines >"$scratch/friendly-$i.json"
done
result "$title" | jq -e '.lines[0] | test("^ /bin/ls  done 0( |$)")' >/dev/null ||
    fail "Friendly's pane title is not as written: $(result "$title" | jq -c .lines)"

gui_disk labels_work WORK
same_script labels_work "$scratch/labels_work.img"
result "$title" | jq -e '.lines[0] | test("^ /bin/ls  done 0( |$)")' >/dev/null ||
    fail "Workstation's pane title is not as written: $(result "$title" | jq -c .lines)"
for i in 0 1 2; do
    result $((first + i)) | jq -c .lines | cmp -s - "$scratch/friendly-$i.json" ||
        fail "console $((3 + i)) differs between the themes: $(result $((first + i)) | jq -c .lines)"
done
grep -q 'THEMES' "$scratch/friendly-2.json" || fail "pane 2 shows no listing: $(cat "$scratch/friendly-2.json")"
echo "gui themes: switching live, icons, borders, a switch over pane content, toolkit roles, a missing theme, labels and the same cells passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
