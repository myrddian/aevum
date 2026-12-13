#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=${REF_ROOT:-$(cd "$tests/../.." && pwd)}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
make -s -C "$root" CC="${CC:-clang}" build/libcons32.a
"${CC:-clang}" -std=c17 -O2 -Wall -Wextra -Werror -I"$root/hardware/include" -I"$root/hardware/cpu" \
    "$tests/list_spacing_vectors.c" "$root/build/libcons32.a" -o "$work/oracle"
"$work/oracle" > "$work/trace"
iverilog -g2012 -s list_spacing_test -o "$work/check" \
    "$tests/../io/cons32_list_spacing.sv" "$tests/list_spacing_test.sv"
vvp "$work/check" "+trace=$work/trace"
