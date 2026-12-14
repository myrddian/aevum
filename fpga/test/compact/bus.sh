#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# CPU microcode drives the shared bus. Inject stalls only in the test copy.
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
verilator --xml-only --xml-output sync.xml --top-module cons32_board_sync core/mister/cons32_board_sync.sv
python3 -B "$tests/ports.py" machine.xml sync.xml >ports.md
python3 -B "$tests/isolation.py" machine.xml
diff -u "$root/fpga/mister/compact-ports.md" ports.md
verilator --binary --timing --assert --top-module board_sync_test -j 2 -Wno-TIMESCALEMOD \
    --Mdir "$work/board" core/mister/cons32_board_sync.sv "$tests/board_sync_test.sv"
"$work/board/Vboard_sync_test"
verilator --binary --timing --assert --top-module dispatch_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/dispatch" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/vr_control.sv "$tests/dispatch_test.sv"
"$work/dispatch/Vdispatch_test"
verilator --binary --timing --assert --top-module pipeline_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/pipeline" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pipeline_test.sv"
"$work/pipeline/Vpipeline_test"
verilator --binary --timing --assert --top-module engine_fault_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/fault" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/engine_fault_test.sv"
"$work/fault/Vengine_fault_test"
python3 -B "$tests/audio_program.py" >audio.uasm
"$images/cons32-microasm" audio.uasm >audio.uco
python3 -B "$tests/audio_program.py" --alias >alias.uasm
"$images/cons32-microasm" alias.uasm >alias.uco
python3 -B "$tests/audio_program.py" --hole >hole.uasm
"$images/cons32-microasm" hole.uasm >hole.uco
sed -i 's/localparam LAST_CLEAR = .*/localparam LAST_CLEAR = 1023;/' core/memory/cons32_sdram.sv
"$images/cons32-microasm" "$tests/single.uasm" >single.uco
sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
sed -i 's/wire terminal=/wire terminal=!cpu_graphics_test.test_hold \&\& /' gfx/vr_control.sv
sed -e 's/input logic gfx_clk,/input logic gfx_clk, test_video_reset,/' \
    -e 's/\.machine_reset(reset)/.machine_reset(reset || test_video_reset)/' \
    core/mister/cons32_machine.sv >cons32_machine.sv
verilator --binary --timing --assert --top-module cpu_graphics_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/sim" -I"$work/gfx" -Wno-TIMESCALEMOD -Wno-WIDTH \
    v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv core/memory/*.sv \
    cons32_machine.sv core/mister/cons32_download.sv "$tests/../sdram_chip.sv" "$tests/cpu_graphics_test.sv"
"$work/sim/Vcpu_graphics_test" +alias
"$work/sim/Vcpu_graphics_test" +hole
"$work/sim/Vcpu_graphics_test" +audio
"$work/sim/Vcpu_graphics_test" +isolation
"$work/sim/Vcpu_graphics_test"
