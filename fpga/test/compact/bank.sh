#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# Supply the Quartus eda/sim_lib/altera_mf.v file as the first argument.
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
for dims in 20:6 8:7 44:9 45:7 45:9 46:7; do
    iverilog -g2012 -s bank_test -DCONS32_QUARTUS \
        -Pbank_test.WIDTH="${dims%:*}" -Pbank_test.BITS="${dims#*:}" -o "$work/bank.vvp" \
        "$tests/../../processor/compact/cons32_cache_bank.sv" "$tests/bank_test.sv" "${1:?Supply altera_mf.v}"
    vvp "$work/bank.vvp"
done
