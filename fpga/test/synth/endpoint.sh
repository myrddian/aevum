#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")/../../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ulimit -c 0
cc -std=c17 -O2 -Wall -Wextra -Werror -Itests/components -Ihardware/include \
    fpga/test/synth/endpoint.c build/libcons32.a -o "$work/reference"
verilator --binary --timing --assert -j 3 --top-module endpoint_test --Mdir "$work/sim" \
    -Ifpga/sound/synth fpga/sound/synth/synth.sv fpga/sound/compact/*.sv fpga/test/synth/endpoint_test.sv
for patch in build/TONE.DSP build/ECHO.DSP; do
    "$work/reference" <"$patch" >"$work/samples.txt"
    (cd "$work" && sim/Vendpoint_test)
done
