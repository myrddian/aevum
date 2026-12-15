#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")/../../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
src=fpga/sound/synth
testdir="$PWD/fpga/test/synth"
verilator --xml-only --xml-output "$work/ports.xml" -I"$src" "$src/synth.sv"
python3 -B "$testdir/ports.py" "$work/ports.xml"
cc -std=c17 -Wall -Wextra -Werror -O2 -c "$testdir/voice.c" -o "$work/voice.o"
verilator --cc --exe --build --assert -j 4 --top-module cons32_synth --Mdir "$work" \
    -I"$src" "$src/synth.sv" "$testdir/check.cpp" "$work/voice.o"
"$work/Vcons32_synth"
verilator --binary --timing --assert -j 4 --top-module factory_test --Mdir "$work/factory" \
    -I"$src" "$src/synth.sv" fpga/sound/cons32_voice.sv fpga/sound/cons32_envelope.sv \
    "$testdir/factory_test.sv"
"$work/factory/Vfactory_test"
