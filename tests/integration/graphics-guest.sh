#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

set -eu

monitor=$1
desktop=$2
kernel=$3
panel_disk=$4 # Boots into the HolyC32 LIBGFX panel.
blank=$5
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

pixel() {
    od -An -tx1 -j "$((16 + 3 * (1024 * $3 + $2)))" -N 3 "$1" | tr -d '[:space:]'
}

panel="$scratch/panel.ppm"
# The blank leaves room for the packed kernel boot, the panel's load with LIBGFX and its first flip.
"$monitor" --native "$kernel" --disk "$panel_disk" --vblanks "$blank" --frame "$panel" >"$scratch/monitor.log"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$desktop" --once --disk "$panel_disk" \
    --vblanks "$blank" --frame "$scratch/desktop.ppm" "$kernel" >"$scratch/desktop.log"
cmp "$panel" "$scratch/desktop.ppm"
test "$(wc -c <"$panel" | tr -d '[:space:]')" = 2359312
test "$(pixel "$panel" 0 0)" = 101820
test "$(pixel "$panel" 312 256)" = f9e79f
test "$(pixel "$panel" 313 257)" = 3282b8
test "$(pixel "$panel" 459 283)" = f9e79f
test "$(pixel "$panel" 458 283)" = 3282b8
test "$(pixel "$panel" 416 328)" = 101820
test "$(pixel "$panel" 432 416)" = e16055
test "$(pixel "$panel" 591 343)" = e16055
echo "The HolyC32 LIBGFX panel shows the expected picture in monitor and SDL"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
