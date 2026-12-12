#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

set -eu

monitor=$1
desktop=$2
kernel=$3
disk=$4
reference=$5 # V1 native demo or the V1/V2 checkpoint harness
guest_disk=$6
guest_frame=$7
raw_blank=$8
guest_blank=$9
shift 9
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

desktop_frame() {
    image=$1 blank=$2 output=$3
    shift 3
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$desktop" "$@" --once --disk "$image" \
        --vblanks "$blank" --frame "$output" "$kernel" >"$scratch/desktop.log"
}

pixel() {
    od -An -tx1 -j "$((16 + 3 * (1024 * $3 + $2)))" -N 3 "$1" | tr -d '[:space:]'
}

if [ "$#" -eq 0 ]; then
    "$monitor" --native "$reference" --vblanks "$raw_blank" --frame "$scratch/raw.ppm" >"$scratch/raw.log"
    cmp "$guest_frame" "$scratch/raw.ppm"
    desktop_frame "$guest_disk" "$guest_blank" build/desktop-graphics.ppm
    cmp "$guest_frame" build/desktop-graphics.ppm
else
    # The checkpoint build waits for a mailbox reply. Both capture hosts leave it parked.
    "$reference" "$kernel" "$guest_disk" 1
    "$monitor" "$@" --native "$kernel" --disk "$guest_disk" --vblanks "$guest_blank" \
        --frame "$scratch/guest.ppm" >"$scratch/guest.log"
    desktop_frame "$guest_disk" "$guest_blank" "$scratch/desktop.ppm" "$@"
    cmp "$guest_frame" "$scratch/guest.ppm"
    cmp "$guest_frame" "$scratch/desktop.ppm"
fi

cp "$guest_disk" "$scratch/panel.img"
printf 'SESSION=/DEMO/GFXPANEL\n' >"$scratch/panel.cfg"
"$disk" "$scratch/panel.img" write "$scratch/panel.cfg" /SYS/BOOT.CFG
panel="$scratch/panel.ppm"
# Wait for the packed kernel boot, the panel's load with LIBGFX linked in and its first flip.
panel_blank=300
"$monitor" "$@" --native "$kernel" --disk "$scratch/panel.img" --vblanks "$panel_blank" \
    --frame "$panel" >"$scratch/panel.log"
desktop_frame "$scratch/panel.img" "$panel_blank" "$scratch/panel-desktop.ppm" "$@"
cmp "$panel" "$scratch/panel-desktop.ppm"
test "$(wc -c <"$panel" | tr -d '[:space:]')" = 2359312
test "$(pixel "$panel" 0 0)" = 101820
test "$(pixel "$panel" 312 256)" = f9e79f
test "$(pixel "$panel" 313 257)" = 3282b8
test "$(pixel "$panel" 458 283)" = f9e79f
test "$(pixel "$panel" 457 283)" = 3282b8
test "$(pixel "$panel" 416 328)" = 101820
test "$(pixel "$panel" 432 416)" = e16055
test "$(pixel "$panel" 591 343)" = e16055
echo "LIBGFX guest demos match the raw indexed desktop and HolyC32 panel RGB fixtures in monitor and SDL"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
