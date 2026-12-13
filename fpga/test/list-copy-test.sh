#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
fpga=$(dirname "$tests")
root=${REF_ROOT:-$(cd "$fpga/.." && pwd)}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
make -s -C "$root" CC="${CC:-clang}" build/libcons32.a
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu" \
    "$tests/list_copy_vectors.c" "$root/build/libcons32.a" -o "$work/oracle"
"$work/oracle" > "$work/trace"
verilator -I"$tests" --binary --timing -Wno-fatal -j 2 --top-module list_copy_test --Mdir "$work/obj" \
    "$fpga/io/cons32_single_dma.sv" "$fpga/io/cons32_single_sequencer.sv" \
    "$fpga/memory"/*.sv \
    "$tests/sdram_chip.sv" "$tests/list_copy_test.sv" >"$work/compile.log" 2>&1 || {
    cat "$work/compile.log" >&2
    exit 1
}
"$work/obj/Vlist_copy_test" "+trace=$work/trace"
make -s -C "$root" CC="${CC:-clang}" build/cons32cc build/native-stack-v6.c32u
"$root/build/cons32cc" --compile-all --isa=6 -I "$root/kernel/include" -I "$root/system/include" \
    -o "$work/bytes.c32n" "$tests/list_copy_bytes.c" "$root/system/libgfx/transfer.c"
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu" \
    -I"$root/hardware/devices" "$tests/list_copy_cpu.c" "$root/build/libcons32.a" -o "$work/cpu"
"$work/cpu" "$root/build/native-stack-v6.c32u" "$work/bytes.c32n"
