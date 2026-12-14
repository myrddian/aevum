#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# CPU microcode drives the shared bus. Inject a pause only in the temporary test wrapper.
set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
images="$root/build"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
python3 -B "$root/fpga/mister/compact.py" "$work"
cd "$work"
mv gfx/v2_review_pkg.sv .
verilator --xml-only --xml-output machine.xml --top-module cons32_machine -Wno-fatal -Wno-WIDTH \
    -Igfx v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv core/memory/*.sv \
    core/mister/cons32_machine.sv core/mister/cons32_download.sv
python3 -B "$tests/ports.py" machine.xml >ports.md
diff -u "$root/fpga/mister/compact-ports.md" ports.md
python3 -B "$tests/audio_program.py" >audio.uasm
"$images/cons32-microasm" audio.uasm >audio.uco
python3 -B "$tests/audio_program.py" --alias >alias.uasm
"$images/cons32-microasm" alias.uasm >alias.uco
sed -i 's/localparam LAST_CLEAR = .*/localparam LAST_CLEAR = 1023;/' core/memory/cons32_sdram.sv
"$images/cons32-microasm" "$tests/single.uasm" >single.uco
sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
sed -e 's/input logic gfx_clk,/input logic gfx_clk, test_hold,/' \
    -e 's/cons32_video_port video(/wire hold; assign gfx_hold = test_hold || hold; cons32_video_port video(/' \
    -e 's/\.pause_guest(gfx_hold)/.pause_guest(hold)/' core/mister/cons32_machine.sv >cons32_machine.sv
verilator --binary --timing --assert --top-module cpu_graphics_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/sim" -I"$work/gfx" -Wno-TIMESCALEMOD -Wno-WIDTH \
    v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv core/memory/*.sv \
    cons32_machine.sv core/mister/cons32_download.sv "$tests/../sdram_chip.sv" "$tests/cpu_graphics_test.sv"
"$work/sim/Vcpu_graphics_test" +alias
"$work/sim/Vcpu_graphics_test" +audio
"$work/sim/Vcpu_graphics_test"
