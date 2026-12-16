#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# Optionally pass the root of an older compact checkout.
set -eu
ulimit -c 0
fixtures=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=${1:-$(cd "$fixtures/../../.." && pwd)}
root=$(cd "$root" && pwd)
src=$root/fpga/test/compact
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
python3 -B "$root/fpga/mister/compact.py" "$work"
cd "$work"
mv gfx/v2_review_pkg.sv .
cp "$src/compact_test.sv" .
cp "$fixtures/slot_loop.svh" shell.svh
if grep -q 'IMAGE_VERSION(4)' core/mister/cons32_machine.sv; then
    python3 -B "$fixtures/slot_loop.py"
else
    python3 -B "$fixtures/slot_loop.py" --legacy-header
fi
sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
sed -i 's/localparam LAST_CLEAR = .*/localparam LAST_CLEAR = 1023;/' core/memory/cons32_sdram.sv
verilator --binary --timing --assert --top-module compact_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/loop" -I"$work/gfx" -Icore/sound -Wno-TIMESCALEMOD -Wno-WIDTH \
    v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv \
    core/memory/*.sv core/mister/cons32_machine.sv core/mister/cons32_download.sv \
    "$src/../sdram_chip.sv" compact_test.sv
"$work/loop/Vcompact_test" +fixture=fetch.uco
"$work/loop/Vcompact_test" +fixture=reads.uco
