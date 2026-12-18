#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

set -eu
ulimit -c 0
tests="$PWD/fpga/test/compact"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -pedantic "$tests/packed_vectors.c" -o oracle
./oracle > vectors
verilator --binary --timing --assert --top-module packed_test -j 3 \
    "$tests/packed_probe.sv" "$tests/packed_test.sv"
obj_dir/Vpacked_test
