#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
fpga=$(dirname "$tests")
root=${REF_ROOT:-$(cd "$fpga/.." && pwd)}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
iverilog -g2012 -s io_test -o "$work/io" "$fpga/io"/*.sv "$tests/io_test.sv" 2>"$work/io.log" || {
    tail -30 "$work/io.log" >&2
    exit 1
}
vvp "$work/io"
iverilog -g2012 -s input_adapters_test -o "$work/input" "$fpga/io"/*.sv "$tests/input_adapters_test.sv" \
    2>"$work/input.log" || { tail -30 "$work/input.log" >&2; exit 1; }
vvp "$work/input"
make -s -C "$root" CC="${CC:-clang}" build/cons32cc build/libcons32.a build/native-stack-v6.c32u
"$root/build/cons32cc" --compile-all -nostart "$tests/io_guest.c" -o "$work/guest.c32n"
printf '\337\233\127\023' >"$work/boot.rom"
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu" \
    -I"$root/hardware/devices" "$tests/io_cpu_trace.c" "$root/build/libcons32.a" -o "$work/oracle"
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" "$tests/adapter_trace.c" \
    "$tests/adapter_trace_cases.c" "$root/build/libcons32.a" -o "$work/adapter_trace"
"$work/adapter_trace" >"$work/adapter.trace"
iverilog -g2012 -s adapter_test -o "$work/adapter" "$fpga/io"/*.sv "$tests/adapter_test.sv" 2>"$work/adapter.log" ||
    { tail -30 "$work/adapter.log" >&2; exit 1; }
vvp "$work/adapter" "+trace=$work/adapter.trace"
"$work/oracle" "$root/build/native-stack-v6.c32u" "$work/guest.c32n" >"$work/trace"
verilator --binary --timing -Wno-fatal -j 1 --top-module io_machine_test --Mdir "$work/obj" \
    "$fpga/io"/*.sv "$fpga/processor"/*.sv "$fpga/memory"/*.sv "$fpga/sound"/*.sv \
    "$fpga/mister/cons32_download.sv" "$fpga/mister/cons32_machine.sv" "$tests/sdram_chip.sv" \
    "$tests/io_machine_test.sv" >"$work/compile.log" 2>&1 || { tail -60 "$work/compile.log" >&2; exit 1; }
"$work/obj/Vio_machine_test" "+trace=$work/trace" "+rom=$work/boot.rom" "+native=$work/guest.c32n" \
    "+ucode=$root/build/native-stack-v6.c32u"
