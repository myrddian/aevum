#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
cd "$root"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
src=fpga/processor/split
cc -std=c17 -O2 -Wall -Wextra -Werror -Ihardware/include -Ihardware/cpu -c hardware/cpu/alu.c -o "$work/alu.o"
cc -std=c17 -O2 -Wall -Wextra -Werror -Ihardware/include -Ihardware/cpu -c "$tests/oracle.c" -o "$work/oracle.o"
cc -std=c17 -O2 -Wall -Wextra -Werror -c "$tests/protection.c" -o "$work/protection.o"
verilator --cc --exe --build -j 3 --assert --top-module split_test -Wall -Wno-UNUSEDSIGNAL \
    --Mdir "$work/exec" fpga/processor/compact/cons32_alu.sv "$src"/cons32_split*.sv "$src"/cons32_radix4.sv \
    "$tests/split_test.sv" "$tests/execute.cpp" "$work/oracle.o" "$work/alu.o" "$work/protection.o"
"$work/exec/Vsplit_test"
verilator --cc --exe --build -j 3 --assert --top-module cons32_predict -Wall -Wno-UNUSEDSIGNAL \
    --Mdir "$work/branch" "$src/cons32_predict.sv" "$tests/predict.cpp"
"$work/branch/Vcons32_predict" "${@}"
for unit in cons32_split_exec cons32_predict; do
    verilator --xml-only --xml-output "$work/$unit.xml" --top-module "$unit" \
        fpga/processor/compact/cons32_alu.sv "$src"/cons32_split*.sv "$src"/cons32_radix4.sv "$src"/cons32_predict.sv
done
python3 -B "$tests/contract.py" "$work/cons32_split_exec.xml" "$work/cons32_predict.xml"
