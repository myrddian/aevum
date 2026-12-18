#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# Sweep the external input-delay envelope with identical and mismatched chips.
set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
mem="$tests/../../memory/compact"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
for top in psx_test psx_copy_test; do
	verilator --binary --timing --assert --top-module "$top" -j 3 -Wno-WIDTH -Wno-TIMESCALEMOD \
		-Werror-UNOPTFLAT --Mdir "$top" "$mem"/../cons32_ram_bus.sv "$mem"/cons32_psx*.sv \
		"$tests/../sdram_chip.sv" "$tests/$top.sv"
done
run() {
	echo "Response delays in ns $1 $2"
	for top in psx_test psx_copy_test; do
		"$top/V$top" +access_ns="$1" +chip1_ns="$2"
	done
}
# Continue past the constrained 7.50 ns to the build 82 model limit.
# Bracket the ideal sample transition including 1 fs clock rounding.
for delay in $(LC_ALL=C seq 2.50 0.01 14.25) 3.906 3.906332 3.906335 3.907; do
	run "$delay" "$delay"
done
run 2.50 7.50
run 7.50 2.50
