#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# The same volatile system disk and kernel on both devices. A guest prints "gb end 0" only
# after the last measurement. Operational failures are fatal, edge counts have no thresholds.
set -eu
mcp=build/aevum-mcp
kernel=build/kernel.c32n
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"graphics-bench","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=100000000
oracle=$GRAPHICS_ARGS
. tests/integration/kernel/session.sh

install_probe() {
    library=build/cost/libg2.o # emulator_2 reports device cost, V2 does not
    [ "$2" != libgfx ] || library=build/compat/libgfx.o
    build/aevumcc --isa=7 -I kernel/include -o "$scratch/bench.o" "tests/benchmarks/$1.${3:-c}"
    build/aevum-ld --libc build/libc.o -o "$scratch/GB" "$scratch/bench.o" "$library"
    system_img=$scratch/$1.img
    cp build/shell.img "$system_img"
    build/aevum-disk "$system_img" put "$scratch/GB" /BIN/GB
}

read_screen() {
    jq -rs 'map(select(.id == 1001))[0].result.structuredContent.lines[]' "$out" >"$scratch/screen"
}

rows() {
    read_screen
    grep -qx 'gb end 0' "$scratch/screen" || fail "$1 incomplete: $(cat "$scratch/screen")"
    awk -v machine="$1" '/^gb / && $2 != "end" { $1 = machine; print }' "$scratch/screen"
}

measure() {
    GRAPHICS_ARGS=$oracle
    if [ "$1" = emulator_1 ]; then
        GRAPHICS_ARGS='--graphics emulator_1'
    fi
    start "$1"
    cmd "run /BIN/GB${3:-}" "$2"
    finish
    rows "$1"
}

case $1 in
    flux)
        system_img=build/flux.img
        for demo in FLUX1 FLUX2 TUNNEL; do
            GRAPHICS_ARGS=$oracle
            if [ "$demo" = FLUX1 ]; then
                GRAPHICS_ARGS='--graphics emulator_1'
            fi
            start "$demo"
            cmd "run /DEMO/$demo bench" 250000000
            finish
            read_screen
            frames=$(grep '^Flux frames ' "$scratch/screen") || fail "$demo incomplete: $(cat "$scratch/screen")"
            setup=$(awk '/^Flux setup / {print $3}' "$scratch/screen")
            [ -n "$setup" ] || fail "$demo missing setup time"
            echo "$demo $frames setup $setup"
        done
        ;;
    scenes)
        install_probe panel-cost libgfx HC
        measure oracle "$STEP_CLOCKS"
        cp build/shell.img "$scratch/duel.img"
        system_img=$scratch/duel.img
        build/aevum-disk "$system_img" put build/bench-soccer/COST /BIN/GB
        measure oracle "$STEP_CLOCKS"
        install_probe gfx-scenes libgfx
        echo 'machine scene streamed submit_edges wait_edges submit_blanks wait_blanks starts final_cost'
        measure oracle "$STEP_CLOCKS"
        oracle='--graphics emulator_2'
        measure minimum "$STEP_CLOCKS"
        install_probe gfx-upload-v1 libgfx
        echo 'machine bytes offset lock edges refusals edges/byte'
        measure emulator_2 800000000 >"$scratch/data"
        awk '{printf "%s %.4f\n", $0, $5 / $2}' "$scratch/data"
        ;;
    pair)
        install_probe gfx-pair libgfx
        measure emulator_1 "$STEP_CLOCKS"
        measure emulator_2 "$STEP_CLOCKS"
        ;;
    text)
        install_probe gfx-text-v1 libgfx
        measure emulator_1 "$STEP_CLOCKS"
        install_probe g2-text libg2
        measure emulator_2 "$STEP_CLOCKS"
        ;;
    upload)
        install_probe gfx-upload-v1 libgfx
        measure emulator_1 1200000000 >"$scratch/data"
        install_probe g2-upload libg2
        measure emulator_2 1200000000 >>"$scratch/data"
        measure emulator_2 1200000000 " locked" >>"$scratch/data"
        echo 'machine bytes offset lock edges refusals bytes/edge'
        awk '{printf "%s %.7f\n", $0, $2 / $5}' "$scratch/data"
        ;;
    video)
        install_probe g2-video libg2
        . tests/benchmarks/g2-video.sh
        ;;
    *) fail "unknown graphics workload $1" ;;
esac

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
