#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.
#
# CONS32_EMULATOR_GRAPHICS: bench_v1_unchanged, bench_env_refusal and bench_v2_boots (Graphics V2
# Stage 6 Task 6). Usage: emulatorbench-env.sh BENCH KERNEL SOCCER PANEL
set -u
bench=$1 kernel=$2 soccer=$3 panel=$4
out=$(mktemp) || exit 1
trap 'rm -f "$out"' EXIT
fail() { echo "emulatorbench-env: $1" >&2; exit 1; }

CONS32_EMULATOR_GRAPHICS=v3 "$bench" "$kernel" "$soccer" "$panel" >"$out" 2>&1
[ $? -eq 2 ] || fail "v3 did not exit 2"
grep -q 'not "v3"' "$out" || fail "refusal does not echo the value"

CONS32_EMULATOR_GRAPHICS=emulator_1 "$bench" "$kernel" "$soccer" "$panel" >"$out" 2>&1 \
	|| fail "v1 run failed"
grep -Eq '^Robo-Soccer duel \| None \| [0-9]+ edges \| [0-9.]+ MHz \| [0-9.]+ ms p99$' "$out" \
	|| fail "duel report line changed"
grep -Eq '^1024 x 768 panel \| None \| [0-9]+ edges \| [0-9.]+ MHz \| [0-9.]+ ms p99$' "$out" \
	|| fail "panel report line changed"
grep -q 'emulator_2' "$out" && fail "emulator_1 run mentions emulator_2"

env -u CONS32_EMULATOR_GRAPHICS "$bench" "$kernel" "$soccer" "$panel" >"$out" 2>&1
[ $? -eq 0 ] || fail "default emulator_2 run failed"
grep -q 'duel | emulator_2, 53603200 device bytes' "$out" || fail "duel V2 device bytes"
grep -Eq '^Robo-Soccer published [0-9]+ scenes in [0-9]+ vblanks$' "$out" || fail "missing scene count"
grep -q 'panel | emulator_2, 53603200 device bytes' "$out" || fail "panel V2 device bytes"
grep -Eq '^1024 x 768 panel \| None \| [0-9]+ edges \| [0-9.]+ MHz \| [0-9.]+ ms p99$' "$out" \
    || fail "missing V2 panel measurement"
echo "emulatorbench-env: ok"
