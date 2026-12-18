#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
p=$root/fpga/processor
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
"${MICROASM:-$root/build/cons32-microasm}" "$root/microcode/native/stack-v6.uasm" > "$work/private.uco"
"${MICROASM:-$root/build/cons32-microasm}" "$root/examples/dispatch.uasm" > "$work/dispatch.uco"
cd "$work"
verilator --binary --timing --assert --top-module private_test -j 2 -Wno-WIDTH -Werror-UNOPTFLAT \
    -I"$tests" --Mdir "$work/test" "$p"/compact/*.sv "$p"/split/*.sv "$p/cons32_context.sv" "$p/cons32_word_valid.sv" \
    "$tests/private_test.sv"
"$work/test/Vprivate_test"
