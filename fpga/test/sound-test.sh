#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
fpga=$(dirname "$tests")
root=${REF_ROOT:-$(cd "$fpga/.." && pwd)}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
make -C "$root" CC="${CC:-clang}" build/libcons32.a
"${CC:-clang}" -std=c17 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/devices" \
    "$tests/sound_vectors.c" "$root/build/libcons32.a" -o "$work/oracle"
case "${1:-small}" in
    small) bits=15 ;;
    full) bits=21 ;;
    *) echo "usage: sh sound-test.sh [small|full]" >&2; exit 2 ;;
esac
"$work/oracle" "${1:-small}" > "$work/trace"
set -- "$fpga"/sound/*.sv "$fpga"/memory/*.sv "$tests/sdram_chip.sv" "$tests/sound_test.sv"
if [ "$bits" = 21 ] || [ "${SIM:-}" = verilator ]; then
    main_bits=15
    if [ "$bits" = 21 ]; then main_bits=24; fi
    verilator --binary --timing -j 4 -Wno-fatal --top-module sound_test --Mdir "$work/obj" \
        -GRAM_BITS="$main_bits" -GSOUND_BITS="$bits" -GCHIP_BITS="$((main_bits + 1))" "$@" \
        > "$work/compile.log" 2>&1 || {
        tail -50 "$work/compile.log" >&2
        exit 1
    }
    "$work/obj/Vsound_test" "+vectors=$work/trace"
    exit
fi
if ! iverilog -g2012 -s sound_test -o "$work/test" "$@" > "$work/compile.log" 2>&1; then
    tail -50 "$work/compile.log" >&2
    exit 1
fi
vvp "$work/test" "+vectors=$work/trace"
