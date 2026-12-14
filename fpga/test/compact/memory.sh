#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
"${CC:-cc}" -std=c17 -Wall -Wextra -Werror -I"$root/hardware/include" \
    "$tests/../sdram_vectors.c" "$root/hardware/memory/bus.c" -o "$work/oracle"
"$work/oracle" > "$work/vectors"
for cache in 0 1; do
    verilator --binary --timing --assert -j 2 --top-module buffered --Mdir "$work/sim$cache" \
        -GCACHE=$cache -Wno-WIDTH -Wno-TIMESCALEMOD "$root/fpga/memory/cons32_ram_bus.sv" \
        "$root/fpga/memory/compact/cons32_sdram.sv" "$tests/../sdram_chip.sv" "$tests/buffered.sv"
    "$work/sim$cache/Vbuffered" "+vectors=$work/vectors"
done
