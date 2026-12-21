#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
fpga=$(dirname "$tests")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
if ! iverilog -g2012 -s mister_machine_test -o "$work/test" "$fpga/processor"/*.sv "$fpga/memory"/*.sv \
    "$fpga/sound"/*.sv "$fpga/io"/*.sv \
    "$fpga/mister/cons32_download.sv" "$fpga/mister/cons32_machine.sv" "$tests/sdram_chip.sv" \
    "$tests/mister_machine_test.sv" > "$work/compile.log" 2>&1; then
    cat "$work/compile.log" >&2
    exit 1
fi
root=${REF_ROOT:-$(cd "$fpga/.." && pwd)}
make -s -C "$root" CC="${CC:-clang}" ODIN="${ODIN:-odin}" build/cons32-microasm build/libcons32.a
"$root/build/cons32-microasm" "$tests/sound-demo.uasm" > "$work/tone-current.uco"
if [ "$#" -eq 0 ]; then
    "$root/build/cons32-microasm" "$root/examples/memory.uasm" >"$work/current.c32u"
fi
python3 -I "$tests/legacy/fixtures.py" sound "$work" "${1:-$work/current.c32u}"
"${CC:-clang}" -std=c17 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/devices" \
    "$tests/sound_cpu_trace.c" "$root/build/libcons32.a" -o "$work/oracle"
"$work/oracle" "$work/tone.uco" > "$work/edges"
"${CC:-clang}" -std=c17 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu" \
    -I"$root/hardware/devices" -I"$root/tests/components" "$tests/soc_copy_trace.c" \
    "$root/tests/components/cpu_harness.c" "$root/build/libcons32.a" -o "$work/copy-oracle"
"$work/copy-oracle" "$work/copy.c32u" ram > "$work/copy-edges"
"$work/copy-oracle" "$work/scratch.c32u" scratch > "$work/scratch-edges"
if ! iverilog -g2012 -s soc_copy_external_test -Psoc_copy_external_test.WITH_WAIT=0 \
     -o "$work/external" "$fpga/processor"/*.sv \
    "$fpga/io/cons32_single_dma.sv" "$fpga/io/cons32_single_sequencer.sv" \
    "$fpga/mister/cons32_download.sv" "$tests/soc_copy_external_test.sv" \
    >"$work/external.log" 2>&1; then
    cat "$work/external.log" >&2
    exit 1
fi
"$work/copy-oracle" "$work/local.c32u" local > "$work/local-edges"
"$work/copy-oracle" "$work/wait.c32u" wait > "$work/wait-edges"
"$work/copy-oracle" "$work/conflict.c32u" conflict > "$work/conflict-edges"
vvp "$work/test" "+image=$work/conflict.c32u" "+copy_trace=$work/conflict-edges" +moves
vvp "$work/test" "+image=$work/wait.c32u" "+copy_trace=$work/wait-edges" +moves
vvp "$work/external" "+image=$work/local.c32u" "+trace=$work/local-edges" +writes=3
vvp "$work/external" "+image=$work/scratch.c32u" "+trace=$work/scratch-edges"
vvp "$work/test" "+image=$work/copy.c32u" "+copy_trace=$work/copy-edges"
vvp "$work/test" "+trace=$work/edges" "+tone=$work/tone.uco" \
    "+image=$work/memory.c32u"
