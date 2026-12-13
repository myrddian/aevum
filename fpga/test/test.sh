#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
rtl=$(cd "$tests/../processor" && pwd)
root=${REF_ROOT:-$(cd "$tests/../.." && pwd)}
make -C "$root" CC="${CC:-clang}" ODIN="${ODIN:-odin}" \
    build/libcons32.a build/dispatch-demo.c32u build/memory-demo.c32u build/native-stack-v6.c32u \
    build/cons32-native build/cons32cc
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

if command -v iverilog >/dev/null && command -v vvp >/dev/null; then
    if ! iverilog -g2012 -s package_bus_test -o "$work/pads" "$rtl"/*.sv "$tests/package_bus_test.sv" \
        >"$work/pads-compile.log" 2>&1; then
        cat "$work/pads-compile.log" >&2
        exit 1
    fi
    vvp "$work/pads"
    sh "$tests/check-copy-ports.sh"
    sh "$tests/list-bus-test.sh"
    sh "$tests/sdram-test.sh"
    sh "$tests/sound-test.sh"
    sh "$tests/mister-machine-test.sh" "$root/build/memory-demo.c32u"
else
    echo "Four-state package pad check skipped (Icarus Verilog unavailable)"
fi
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu" \
    -c "$tests/compare.c" -o "$work/compare.o"
components="$root/tests/components"
# Redirect only the test objects. The library retains its independent CPU implementation.
for unit in harness sequencer_test bus_test stack_test coherence_test return_test packed_boundary_test packed_test \
    mret_test irq_test fault_test refusal_test; do
    set --
    if [ "$unit" = packed_test ] || [ "$unit" = sequencer_test ]; then
        set -- -Dcons32_cpu_reset=rtl_reset -Dcons32_cpu_snoop_ram_write=rtl_snoop \
            -Dcons32_cpu_write_control=rtl_write_control -Dcons32_cpu_write_dispatch=rtl_write_dispatch
    fi
    if [ "$unit" = sequencer_test ]; then
        set -- "$@" -Dcons32_cpu_load_program=rtl_load_default -Dcons32_cpu_tick=rtl_tick_default
    fi
    "${CC:-clang}" "$@" -std=c17 -O2 -I"$root/hardware/include" -I"$root/hardware/cpu" -I"$root/hardware/devices" \
        -Dcons32_cpu_load_program_profile=rtl_load -Dcons32_cpu_tick_bus=rtl_tick \
        -c "$components/cpu_$unit.c" -o "$work/cpu_$unit.o"
done
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$components" -I"$root/hardware/include" \
    -I"$root/hardware/cpu" -c "$tests/stack_ports.c" -o "$work/cpu_stack_ports.o"
ar rcs "$work/components.a" "$work"/cpu_*.o
verilator --cc --exe --build -j 4 --top-module cons32_lockstep --Mdir "$work" \
    -CFLAGS "-I$root/hardware/include" -LDFLAGS "$work/compare.o $work/components.a $root/build/libcons32.a" \
    "$rtl"/*.sv "$tests/cons32_lockstep.sv" "$tests/test.cpp" "$tests/component.cpp"
for guest in add stack-exchange stack-underflow stack-far; do
    "$root/build/cons32-native" asm "$tests/$guest.s32" > "$work/$guest.c32n"
done
"$root/build/cons32cc" --compile-all -nostart "$tests/guest.c" -o "$work/guest.c32n"
"$work/Vcons32_lockstep" "$root/build/dispatch-demo.c32u" "$root/build/memory-demo.c32u" \
    "$root/build/native-stack-v6.c32u" "$work/add.c32n" "$work/stack-exchange.c32n" "$work/stack-underflow.c32n" \
    "$work/stack-far.c32n" "$work/guest.c32n"
