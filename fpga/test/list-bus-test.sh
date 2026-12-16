#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=${REF_ROOT:-$(cd "$tests/../.." && pwd)}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
make -s -C "$root" CC="${CC:-clang}" ODIN="${ODIN:-odin}" build/libcons32.a
cc=${CC:-clang}
set -- -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu"
# Keep production grant, completion, latch and visit logic. Drive its requester boundaries in isolation.
"$cc" "$@" -Dlist_bus_edge=oracle_edge -Dcompact_list_bus_edge=oracle_compact_edge \
    -Dlist_request=fixture_request -Dlist_pcm_request=fixture_pcm \
    -Dcons32_sequencer_edge=fixture_cpu -Dlist_step=fixture_step -c "$root/hardware/cpu/list_bus.c" -o "$work/bus.o"
"$cc" "$@" "$tests/list_bus_vectors.c" "$work/bus.o" "$root/build/libcons32.a" -o "$work/oracle"
"$work/oracle" > "$work/vectors"
iverilog -g2012 -s list_bus_test -o "$work/test" "$tests/../processor/cons32_list_bus.sv" "$tests/list_bus_test.sv"
vvp "$work/test" "+vectors=$work/vectors"
"$cc" "$@" -I"$root/hardware/devices" -I"$root/tests/components" "$tests/list_bus_machine.c" \
    "$root/tests/components/cpu_harness.c" "$root/build/libcons32.a" -o "$work/machine"
"$work/machine" "$work/microcode.hex" > "$work/machine-trace"
if ! iverilog -g2012 -s list_bus_machine_test -o "$work/machine-test" "$tests/../processor"/*.sv \
    "$tests/list_bus_machine_test.sv" > "$work/compile.log" 2>&1; then
    cat "$work/compile.log" >&2
    exit 1
fi
vvp "$work/machine-test" "+image=$work/microcode.hex" "+vectors=$work/machine-trace"
