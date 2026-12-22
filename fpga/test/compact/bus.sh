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
for bits in 24 25; do
    verilator --xml-only -DCONS32_SPLIT_NATIVE --xml-output "machine$bits.xml" --top-module cons32_machine \
        -GRAM_BITS="$bits" -Wno-fatal -Wno-WIDTH -Icore/sound -Igfx v2_review_pkg.sv gfx/*.sv core/processor/*.sv \
        core/io/*.sv core/sound/*.sv core/memory/*.sv core/mister/cons32_machine.sv core/mister/cons32_download.sv
    python3 -B "$tests/isolation.py" "machine$bits.xml" "$bits"
done
verilator --xml-only --xml-output sync.xml --top-module cons32_board_sync core/mister/cons32_board_sync.sv
python3 -B "$tests/ports.py" machine24.xml sync.xml machine25.xml >ports.md
diff -u "$root/fpga/mister/compact-ports.md" ports.md
verilator --binary --timing --assert --top-module psx_test -j 3 -Wno-WIDTH -Wno-TIMESCALEMOD \
    -Werror-UNOPTFLAT --Mdir "$work/psx" core/memory/cons32_ram_bus.sv core/memory/cons32_psx*.sv \
    "$tests/../sdram_chip.sv" "$tests/psx_test.sv"
"$work/psx/Vpsx_test"
verilator --binary --timing --assert --top-module psx_test -GFULL=1 -j 3 -Wno-WIDTH -Wno-TIMESCALEMOD \
    -Werror-UNOPTFLAT --Mdir "$work/full" core/memory/cons32_ram_bus.sv core/memory/cons32_psx*.sv \
    "$tests/../sdram_chip.sv" "$tests/psx_test.sv"
"$work/full/Vpsx_test"
verilator --binary --timing --assert --top-module fixed_dma_test -j 2 --Mdir "$work/fixed" \
    core/io/cons32_single_dma.sv core/io/cons32_compact_seq.sv "$tests/fixed_dma_test.sv"
"$work/fixed/Vfixed_dma_test"
verilator --binary --timing --assert --top-module prefetch_test -j 2 -Wno-WIDTH -Wno-TIMESCALEMOD \
    -Werror-UNOPTFLAT --Mdir "$work/prefetch" core/memory/cons32_ram_bus.sv core/memory/cons32_sdram.sv \
    "$tests/../sdram_chip.sv" "$tests/prefetch_test.sv"
"$work/prefetch/Vprefetch_test"
for bits in 24 25; do
    verilator --binary --timing --assert --top-module dcache_test -j 2 -Wno-WIDTH -Werror-UNOPTFLAT \
        -GRAM_BITS="$bits" --Mdir "$work/dcache$bits" core/processor/cons32_cache_bank.sv \
        core/processor/cons32_dcache.sv "$tests/dcache_test.sv"
    "$work/dcache$bits/Vdcache_test"
    for block in 0 1; do
        path="$work/csc-$bits-$block"
        verilator --binary --timing --assert --top-module csc_test -I"$tests" -j 2 -Wno-WIDTH -Werror-UNOPTFLAT \
            -GBLOCK="$block" -GRAM_BITS="$bits" --Mdir "$path" core/processor/cons32_csc.sv \
            core/processor/cons32_csc_decode.sv core/processor/cons32_cache_bank.sv \
            core/io/cons32_compact_seq.sv core/io/cons32_single_dma.sv \
            "$tests/csc_test.sv"
        "$path/Vcsc_test"
    done
done
verilator --binary --timing --assert --top-module icache_test -j 2 -Wno-WIDTH -Werror-UNOPTFLAT \
    --Mdir "$work/icache" core/processor/cons32_icache.sv core/processor/cons32_cache_bank.sv "$tests/icache_test.sv"
"$work/icache/Vicache_test"
verilator --binary --timing --assert --top-module stream_test -j 2 -Wno-WIDTH -Werror-UNOPTFLAT \
    --Mdir "$work/stream" core/processor/*.sv "$tests/stream_test.sv"
"$work/stream/Vstream_test"
verilator --cc --exe --build --top-module cons32_operand_file -j 2 --Mdir "$work/operands" \
    core/processor/cons32_operand_file.sv "$tests/operand_file.cpp"
"$work/operands/Vcons32_operand_file"
verilator --binary --timing --assert --top-module board_sync_test -j 2 -Wno-TIMESCALEMOD \
    --Mdir "$work/board" core/mister/cons32_board_sync.sv "$tests/board_sync_test.sv"
"$work/board/Vboard_sync_test"
verilator --binary --timing --assert --top-module profile_probe -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/profile" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/profile_probe.sv"
"$work/profile/Vprofile_probe"
diff -u "$root/fpga/test/compact/mister-compact-probes.csv" mister-compact-probes.csv
echo 'PASS compact graphics register replies match build 51'
verilator --binary --timing --assert --top-module dispatch_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/dispatch" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/vr_control.sv "$tests/dispatch_test.sv"
"$work/dispatch/Vdispatch_test"
verilator --binary --timing --assert --top-module palette_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/palette" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/vr_palette.sv "$tests/palette_test.sv"
"$work/palette/Vpalette_test"
verilator --binary --timing --assert --top-module pipeline_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/pipeline" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pipeline_test.sv"
"$work/pipeline/Vpipeline_test"
verilator --binary --timing --assert --top-module input_cache_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/input_cache" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/input_cache_test.sv"
"$work/input_cache/Vinput_cache_test"
verilator --xml-only --flatten --xml-output pp.xml --top-module v2_review -DPP_EIGHT \
    -Wno-fatal -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv
python3 -B "$tests/screen.py" pp.xml --check-pp-port
verilator --binary --timing --assert --top-module pp_port_test -j 2 -Wno-WIDTH -Werror-UNOPTFLAT \
    --Mdir "$work/port" v2_review_pkg.sv gfx/pp_issue_port.sv "$tests/pp_port_test.sv"
"$work/port/Vpp_port_test"
verilator --binary --timing --assert --top-module pp_issue_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/pp_issue" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pp_issue_test.sv"
"$work/pp_issue/Vpp_issue_test"
verilator --binary --timing --assert --top-module pp_pipeline_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/pp_pipeline" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pp_pipeline_test.sv"
"$work/pp_pipeline/Vpp_pipeline_test"
verilator --binary --timing --assert --top-module pp_context_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/pp_context" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pp_context_test.sv"
"$work/pp_context/Vpp_context_test"
verilator --binary --timing --assert --top-module pp_vector_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/pp_vector" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pp_vector_test.sv"
"$work/pp_vector/Vpp_vector_test"
verilator --binary --timing --assert --top-module managed_pp_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/managed_pp" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/managed_pp_test.sv"
"$work/managed_pp/Vmanaged_pp_test"
verilator --binary --timing --assert --top-module packed_write_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/packed" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/packed_write_test.sv"
"$work/packed/Vpacked_write_test"
verilator --binary --timing --assert --top-module copy_test -j 3 -Igfx -Wno-WIDTH \
    --Mdir "$work/copy" v2_review_pkg.sv gfx/vr_blitter.sv "$tests/copy_test.sv"
"$work/copy/Vcopy_test"
verilator --binary --timing --assert --top-module copy_bus_test -j 3 -Igfx -Wno-WIDTH \
    --Mdir "$work/ddr_copy" v2_review_pkg.sv gfx/vr_blitter.sv gfx/vr_fabric.sv gfx/vr_ddr_bridge.sv \
    "$tests/copy_bus_test.sv"
"$work/ddr_copy/Vcopy_bus_test"
verilator --binary --timing --assert --top-module band_pipeline_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/band_pipeline" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/band_pipeline_test.sv"
"$work/band_pipeline/Vband_pipeline_test"
verilator --binary --timing --assert --top-module engine_fault_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/fault" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/engine_fault_test.sv"
"$work/fault/Vengine_fault_test"
python3 -B "$tests/register_program.py" >stack.uco
python3 -B "$tests/register_program.py" --native >indexed.uco
python3 -B "$tests/audio_program.py" >audio.uasm
"$images/cons32-microasm" audio.uasm >audio.uco
python3 -B "$tests/audio_program.py" --dsp >dsp.uasm
"$images/cons32-microasm" dsp.uasm >dsp.uco
python3 -B "$tests/audio_program.py" --alias >alias.uasm
"$images/cons32-microasm" alias.uasm >alias.uco
python3 -B "$tests/audio_program.py" --hole >hole.uasm
"$images/cons32-microasm" hole.uasm >hole.uco
sed -i 's/parameter integer CLEAR_BYTES=.*/parameter integer CLEAR_BYTES=4096) (/' core/memory/cons32_psx_port.sv
"$images/cons32-microasm" "$tests/single.uasm" >single.uco
sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
verilator --binary --timing --assert --top-module band_output_test -DPP_EIGHT -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/band" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/band_output_test.sv"
"$work/band/Vband_output_test"
"$work/band/Vband_output_test" +clear
"$work/band/Vband_output_test" +stream
verilator --binary --timing --assert --top-module pp_compute_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/compute" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pp_compute_test.sv"
"$work/compute/Vpp_compute_test"
"$work/compute/Vpp_compute_test" +lookup
"$work/compute/Vpp_compute_test" +job +reject
"$work/compute/Vpp_compute_test" +job +abort
"$work/compute/Vpp_compute_test" +half
"$work/compute/Vpp_compute_test" +word
"$work/compute/Vpp_compute_test" +job
"$work/compute/Vpp_compute_test" +job +half
"$work/compute/Vpp_compute_test" +job +word
"$work/compute/Vpp_compute_test" +job +word +bulk
"$work/compute/Vpp_compute_test" +job +word +bulk +scan
for format in byte half word; do
    "$work/compute/Vpp_compute_test" +job +bulk +short "+$format"
done
"$work/compute/Vpp_compute_test" +job +bulk +short +word +jitter
verilator --binary --timing --assert --top-module band_hazard_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/hazard" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/band_hazard_test.sv"
"$work/hazard/Vband_hazard_test"
verilator --binary --timing --assert --top-module display_write_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/display" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/display_write_test.sv"
"$work/display/Vdisplay_write_test"
verilator --binary --timing --assert --top-module lost_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/lost" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/lost_test.sv"
"$work/lost/Vlost_test"
verilator --binary --timing --assert --top-module truecolour_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/truecolour" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/truecolour_test.sv"
"$work/truecolour/Vtruecolour_test"
sed -i 's/wire terminal=/wire terminal=!cpu_graphics_test.test_hold \&\& /' gfx/vr_control.sv
sed -i 's/\.machine_reset(guest_reset)/.machine_reset(guest_reset || cpu_graphics_test.test_video_reset)/' \
    core/io/cons32_csc_media.sv
sed -e 's/input logic gfx_clk,/input logic gfx_clk, test_video_reset,/' \
    core/mister/cons32_machine.sv >cons32_machine.sv
verilator --binary --timing --assert --top-module cpu_graphics_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
    --Mdir "$work/sim" -I"$work/gfx" -Icore/sound -Wno-TIMESCALEMOD -Wno-WIDTH \
    v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv core/memory/*.sv \
    cons32_machine.sv core/mister/cons32_download.sv "$tests/../sdram_chip.sv" "$tests/cpu_graphics_test.sv"
"$work/sim/Vcpu_graphics_test" +stack
"$work/sim/Vcpu_graphics_test" +indexed
"$work/sim/Vcpu_graphics_test" +alias
"$work/sim/Vcpu_graphics_test" +hole
"$work/sim/Vcpu_graphics_test" +audio
"$work/sim/Vcpu_graphics_test" +dsp
"$work/sim/Vcpu_graphics_test" +isolation
"$work/sim/Vcpu_graphics_test"
