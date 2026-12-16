#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# Run from a CONS-32 tree with build/font8x16.bin, using Verilator 5.020.
# Default checks historical graphics paths. Example custom source/target
# sh fpga/test/compact/screen.sh --source 'u_control[.]length$' --target 'u_drain[.]position$'
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
python3 -B "$root/fpga/mister/compact.py" "$work"
cd "$work"
mv gfx/v2_review_pkg.sv .
verilator --xml-only --flatten --xml-output machine.xml --top-module cons32_machine -Wno-fatal -Wno-WIDTH \
    -Icore/sound -Igfx v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv core/memory/*.sv \
    core/mister/cons32_machine.sv core/mister/cons32_download.sv
if [ "$#" -eq 0 ]; then
    set -- --graphics --limit 1
fi
python3 -B "$tests/screen.py" machine.xml "$@"
