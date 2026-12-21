#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# MICRO points to the same native-stack-v6.c32u for both builds.
# Optionally set SCALAR72 to the absolute path of the control checkout.
set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
micro=${MICRO:-"$root/build/native-stack-v6.c32u"}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
python3 -B "${SCALAR72:-$root}/fpga/mister/compact.py" "$work"
cd "$work"
mv gfx/v2_review_pkg.sv .
sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
if [ -n "${SCALAR72:-}" ]; then
    sed -i 's/localparam LAST_CLEAR = .*/localparam LAST_CLEAR = 1023;/' core/memory/cons32_sdram.sv
    sed 's/`ifdef TEST_BANDS/`ifdef TEST_COPY\n    `include "copy.svh"\n`elsif TEST_BANDS/' \
        "$SCALAR72/fpga/test/compact/compact_test.sv" >replay.sv
    set -- -DSCALAR72
else
    sed -i 's/parameter integer CLEAR_BYTES=.*/parameter integer CLEAR_BYTES=4096) (/' core/memory/cons32_psx_port.sv
    # Only the test copy accepts a synthetic reader on the idle PCM port.
    pcm_from='\.aux_valid(pcm_valid),\.aux_write(pcm_write),\.aux_word(pcm_word)'
    pcm_to='.aux_valid(pcm_valid || compact_test.pcm_inject),'
    pcm_to="$pcm_to"'.aux_write(compact_test.pcm_inject ? 0 : pcm_write),'
    pcm_to="$pcm_to"'.aux_word(compact_test.pcm_inject ? 0 : pcm_word)'
    sed -i "s/$pcm_from/$pcm_to/" core/mister/cons32_machine.sv
    cp "$tests/compact_test.sv" replay.sv
    verilator --binary --timing --assert --top-module psx_copy_test -j 2 -Wno-WIDTH \
        -Wno-TIMESCALEMOD -Werror-UNOPTFLAT --Mdir direct core/memory/cons32_psx96.sv \
        "$tests/../sdram_chip.sv" "$tests/psx_copy_test.sv"
    direct/Vpsx_copy_test
    set --
fi
verilator --binary --timing --assert --top-module compact_test -j 4 -Wno-fatal -Werror-UNOPTFLAT \
    -I"$tests" -Igfx -Icore/sound -Wno-TIMESCALEMOD -Wno-WIDTH -DTEST_COPY "$@" \
    v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv \
    core/memory/*.sv core/mister/cons32_machine.sv core/mister/cons32_download.sv \
    "$tests/../sdram_chip.sv" ./replay.sv
for b in 0 1 2; do
    python3 - "$b" <<'PY'
from struct import pack
import sys
bs = int(sys.argv[1])
code = bytearray()
def lit(n):
    code.extend(pack('<HI', 0x1fe, n))
def store(a, n):
    lit(n)
    lit(a)
    code.extend(pack('<H', 13))
for b in range(bs):
    base = 4096 + 64*b
    for offset, value in enumerate([base, 2, base+16, 1]):
        store(0xf005e100+128*b+4*offset, value)
for b in range(bs):
    store(0xf005e124+128*b, 1)
open('solo.bin', 'wb').write(code+pack('<H', 0xff0e)*32)
for n in [131072, 65536, 16384]:
    lit(n)
open('move.bin', 'wb').write(code+pack('<H', 62)+pack('<H', 67)*64)
PY
    set -- "+micro=$micro" +src=65536 +dst=131072 "+banks=$b"
    obj_dir/Vcompact_test "$@" +code=move.bin +words=16384 "+log=move$b"
    if [ "$b" -eq 2 ] && [ -z "${SCALAR72:-}" ]; then
        obj_dir/Vcompact_test "$@" +code=move.bin +words=16384 +log=pcm2 +pcm
    fi
    if [ "$b" -eq 1 ]; then
        obj_dir/Vcompact_test "$@" +code=solo.bin +words=0 +log=swap +solo +swap
        obj_dir/Vcompact_test "$@" +code=solo.bin +words=0 +log=skew +solo +skew
    fi
    if [ "$b" -gt 0 ]; then
        obj_dir/Vcompact_test "$@" +code=solo.bin +words=0 "+log=solo$b" +solo
    fi
done
