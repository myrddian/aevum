#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

set -eu
out=build/pp-v2
if [ "${1:-}" = "--tram" ]; then
    out=build/tram-v2
elif [ "${1:-}" = "--banks" ]; then
    out=build/banks-v2
elif [ "${1:-}" = "--refills" ]; then
    out=build/refills-v2
fi
mkdir -p "$out"
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

boot() {
    cp "$1" "$scratch/session.img"
    printf 'SESSION=%s\n' "$2" >"$scratch/boot.cfg"
    build/aevum-disk "$scratch/session.img" write "$scratch/boot.cfg" /SYS/BOOT.CFG
}

profile_run() {
    case_name=$1
    shift
    if [ "$out" = build/tram-v2 ]; then
        set -- "$@" --tram-trace "$out/$case_name.tram"
    elif [ "$out" = build/banks-v2 ]; then
        set -- "$@" --bank-trace "$out/$case_name.bnk"
    elif [ "$out" = build/refills-v2 ]; then
        set -- "$@" --refill-trace "$out/$case_name.rfl"
    fi
    "$@" --tram-ways "${TRAM_WAYS:-2}" --gfx-profile "$out/$case_name.jsonl"
}

identity() {
    profile_run "$1" build/aevum-gfxdiff ${3:-} build/kernel.c32n \
        "$scratch/session.img" "$2" >"$out/$1.checkpoints"
    tail -1 "$out/$1.checkpoints"
}

capture() {
    # GRAPHICS_ARGS is the Makefile's list of oracle switches.
    # shellcheck disable=SC2086
    profile_run "$1" build/aevum-monitor --native build/kernel.c32n $GRAPHICS_ARGS --disk "$2" --disk-volatile \
        --vblanks "$3" >"$out/$1.log"
    tail -1 "$out/$1.log"
}

boot build/system.img /BIN/TST/GFXID
build/aevum-disk "$scratch/session.img" put build/gfxid/scene /BIN/TST/GFXID
identity scene 18
boot build/system.img /BIN/TST/GFXID
build/aevum-disk "$scratch/session.img" put build/gfxid/scene_small /BIN/TST/GFXID
identity small 25
identity minimum 25 --minimum

boot build/system-v2.img /DEMO/COPBLIT2
build/aevum-disk "$scratch/session.img" rm /DEMO/COPBLIT2
build/aevum-disk "$scratch/session.img" put build/cost/COPBLIT2 /DEMO/COPBLIT2
capture copblit "$scratch/session.img" 240
boot build/system.img /BIN/GBTEXT
build/aevumcc --isa=7 -I kernel/include -o "$scratch/text.o" tests/benchmarks/g2-text.c
build/aevum-ld --libc build/libc.o -o "$scratch/GBTEXT" "$scratch/text.o" build/cost/libg2.o
build/aevum-disk "$scratch/session.img" put "$scratch/GBTEXT" /BIN/GBTEXT
capture text "$scratch/session.img" 200
capture affine build/flux-v2.img 180
capture tunnel build/flux-tunnel.img 180
capture soccer build/bench-soccer-v2.img 480
profile_run tunnel-min build/aevum-monitor --native build/kernel.c32n --graphics emulator_2 \
    --disk build/flux-tunnel.img --disk-volatile --vblanks 180 >"$out/tunnel-min.log"
if [ "$out" = build/pp-v2 ]; then
    python3 -B tests/benchmarks/pp-v2.py "$out"
fi

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
