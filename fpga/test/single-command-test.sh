#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
fpga=$(dirname "$tests")
root=${REF_ROOT:-$(cd "$fpga/.." && pwd)}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
sh "$tests/check-copy-ports.sh"
make -s -C "$root" CC="${CC:-clang}" build/libcons32.a
verilator --binary --timing -Wno-fatal -j 2 --top-module single_service_test --Mdir "$work/service" \
    "$fpga/io/cons32_single_dma.sv" "$fpga/io/cons32_single_sequencer.sv" \
    "$fpga/processor/cons32_single_cpu_port.sv" \
    "$tests/single_service_test.sv" >"$work/service.log" 2>&1 || {
    cat "$work/service.log" >&2
    exit 1
}
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu" \
    -I"$root/hardware/devices" "$tests/single_mmio_vectors.c" "$root/build/libcons32.a" -o "$work/mmio"
"$work/mmio" > "$work/bank"
"$work/service/Vsingle_service_test" "+bank=$work/bank"
