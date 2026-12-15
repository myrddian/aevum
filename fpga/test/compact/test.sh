#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# Run from any directory. --boot exercises production clears and downloads.
set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
images=${GUEST_BUILD:-"$root/build"}
boot=${1:-}
case "$boot" in
    ""|--boot) ;;
    *) echo "usage: sh test.sh [--boot]" >&2; exit 2 ;;
esac
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
python3 -B "$root/fpga/mister/compact.py" "$work"
cd "$work"
mv gfx/v2_review_pkg.sv .
smoke_setup() {
    "$images/cons32-microasm" "$tests/bands.uasm" >bars.uco
    verilator --binary --timing --assert --top-module handoff -j 2 -Wno-WIDTH --Mdir "$work/loader" \
        "$tests/handoff.sv" core/mister/cons32_download.sv core/io/cons32_native_loader.sv \
        core/io/cons32_disk.sv core/io/cons32_sector_buffer.sv core/io/cons32_io_ram.sv
    for disk in shell system; do
        "$work/loader/Vhandoff" "+kernel=$images/kernel.c32n" "+micro=$images/native-stack-v6.c32u" \
            "+disk=$images/$disk.img"
    done
    sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
    sed 's/localparam LAST_CLEAR = .*/localparam LAST_CLEAR = 1023;/' core/memory/cons32_sdram.sv >cons32_sdram.sv
    sed "s/16'ha55a/16'h0000/" "$tests/../sdram_chip.sv" >sdram_chip.sv
}
simulate() {
    variant=$1
    shift
    verilator --binary --timing --assert --top-module compact_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
        --Mdir "$work/$variant" -I"$tests" -I"$work/gfx" -Icore/sound -Wno-TIMESCALEMOD -Wno-WIDTH "$@" \
        v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv \
        core/memory/cons32_ram_bus.sv core/mister/cons32_machine.sv core/mister/cons32_download.sv \
        cons32_sdram.sv sdram_chip.sv "$tests/compact_test.sv"
}
if [ "$boot" = --boot ]; then
    cp core/memory/cons32_sdram.sv "$tests/../sdram_chip.sv" .
    simulate cold
    "$work/cold/Vcompact_test" +shell +cold "+disk=$images/shell.img" \
        "+micro=$images/native-stack-v6.c32u" "+kernel=$images/kernel.c32n"
    exit 0
fi
smoke_setup
simulate bands -DTEST_BANDS
"$work/bands/Vcompact_test"
simulate shell
cp "$images/shell.img" "$work/probe.img"
"$images/cons32-disk" "$work/probe.img" put "$images/compact-probe" /BIN/PROBE
"$work/shell/Vcompact_test" +shell +probe "+disk=$work/probe.img" "+micro=$images/native-stack-v6.c32u" \
    "+kernel=$images/kernel.c32n"
