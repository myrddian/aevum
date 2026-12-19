#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# TRUECOL (ADR 0071) as the boot session of the compact emulator. While it animates, the composed
# frame is 1024 x 768 true colour: the gradients, both panels, the colour field and a label hold
# the colours system/diag/truecol.c draws, words the C model shows without a palette.
set -eu

monitor=$1
kernel=$2
disk_tool=$3
system_img=$4
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT

fail() {
    echo "truecol: $*" >&2
    exit 1
}

cp "$system_img" "$scratch/tc.img"
printf 'SESSION=/DEMO/TRUECOL\n' >"$scratch/boot.cfg"
"$disk_tool" "$scratch/tc.img" write "$scratch/boot.cfg" /SYS/BOOT.CFG
"$monitor" --native "$kernel" --disk "$scratch/tc.img" --disk-volatile --graphics v2 \
    --vblanks 600 --frame "$scratch/tc.ppm" >"$scratch/tc.log" 2>&1 ||
    fail "cons32-monitor failed: $(cat "$scratch/tc.log")"
[ "$(head -c 16 "$scratch/tc.ppm" | tr '\n' ' ')" = "P6 1024 768 255 " ] ||
    fail "the frame is not 1024 x 768"
pixel() {
    od -An -tx1 -j "$((16 + 3 * (1024 * $2 + $1)))" -N 3 "$scratch/tc.ppm" | tr -d '[:space:]'
}
check() {
    [ "$(pixel "$1" "$2")" = "$3" ] || fail "pixel ($1, $2) is $(pixel "$1" "$2"), not $3"
}
check 0 0 1020a0
check 1000 700 f9f9f9
check 100 150 e03030
check 300 300 30e060
check 650 145 0a14f5
check 70 45 101854
echo "truecol: gradients, panels, the colour field and a label are true colour"
