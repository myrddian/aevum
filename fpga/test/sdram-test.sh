#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=${REF_ROOT:-$(cd "$tests/../.." && pwd)}
rtl=${PROCESSOR_RTL:-"$tests/../processor"}
case "${1:-}" in
    "") bits=15 ;;
    full) bits=24 ;;
    capacity) bits=27 ;;
    *) echo "usage: sh sdram-test.sh [full|capacity]" >&2; exit 2 ;;
esac
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
"${CC:-cc}" -std=c17 -Wall -Wextra -Werror -I"$root/hardware/include" \
    -DRAM_BITS="$bits" "$tests/sdram_vectors.c" "$root/hardware/memory/bus.c" -o "$work/oracle"
"$work/oracle" > "$work/vectors"
make -s -C "$root" CC="${CC:-clang}" ODIN="${ODIN:-odin}" build/libcons32.a
"${CC:-cc}" -std=c17 -Wall -Wextra -Werror -I"$root/hardware/include" \
    "$tests/sdram_cpu_trace.c" "$root/build/libcons32.a" -o "$work/cpu-trace"
"$work/cpu-trace" > "$work/trace"
if [ "$bits" -gt 15 ]; then
    verilator --binary --timing -j 4 -Wno-fatal --top-module sdram_test --Mdir "$work/obj" \
        -GRAM_BITS="$bits" -GCHIP_BITS=27 "$rtl"/*.sv "$tests/../memory"/*.sv \
        "$tests/sdram_chip.sv" "$tests/sdram_test.sv" > "$work/build.log" 2>&1 || {
        cat "$work/build.log" >&2
        exit 1
    }
    "$work/obj/Vsdram_test" "+vectors=$work/vectors" "+trace=$work/trace"
    exit
fi
if ! iverilog -g2012 -s sdram_test -o "$work/test" "$rtl"/*.sv "$tests/../memory"/*.sv \
    "$tests/sdram_chip.sv" "$tests/sdram_test.sv" > "$work/compile.log" 2>&1; then
    cat "$work/compile.log" >&2
    exit 1
fi
vvp "$work/test" "+vectors=$work/vectors" "+trace=$work/trace"
