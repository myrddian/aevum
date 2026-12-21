# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
derive_pll_clocks
set buffered [file exists gfx/v2_review.sv]
set mem_period [expr {$buffered ? 10.416667 : 7.8125}]
set pll_out {}
foreach_in_collection clk [get_clocks {*|mem_pll|*|divclk}] {
    if {abs([get_clock_info -period $clk] - $mem_period) < 0.01} {
        # Only output 4 drives the forwarded clock in the compact PHY.
        if {$buffered && ![regexp {general\[4\]} [get_clock_info -name $clk]]} {continue}
        set pll_out [get_clock_info -targets $clk]
    }
}
if {[get_collection_size $pll_out] != 1} {error "could not identify the fitted memory PLL output"}
set core_clocks {*|mem_pll|*|divclk xsds_ck}
if {!$buffered} {
    set guest_q [get_pins -compatibility_mode {*|ram|cpu_clk*|q}]
    create_generated_clock -name cons32_cpu -source $pll_out -divide_by 8 $guest_q
    lappend core_clocks cons32_cpu
}
if {$buffered} {
    # ALTDDIO_OUT inverts the phase-shifted 96 MHz PLL output.
    create_generated_clock -name xsds_ck -source $pll_out -edges {2 3 4} [get_ports SDRAM_CLK]
} else {
    create_generated_clock -name xsds_ck -source $pll_out -divide_by 1 [get_ports SDRAM_CLK]
}

# The template's demo PLL clock group does not match emu|mem_pll.
# CPU, video, forwarded SDRAM and the core reference remain related.
set_clock_groups -asynchronous \
    -group [get_clocks $core_clocks] \
    -group [get_clocks {pll_hdmi|*|divclk pll_audio|*|divclk spi_sck hdmi_sck *|h2f_user0_clk FPGA_CLK1_50 FPGA_CLK3_50}]

# AS4C32M16SB-7. Assumed one-way board flight 0..0.75 ns, including connector.
# Output delays use data minus clock flight. Reads include clock plus data flight.
set dq [get_ports {SDRAM_DQ[*]}]
set outputs [get_ports {SDRAM_A[*] SDRAM_BA[*] SDRAM_nRAS SDRAM_nCAS SDRAM_nWE SDRAM_DQ[*]}]
set_output_delay -clock xsds_ck -max 2.25 $outputs
set_output_delay -clock xsds_ck -min -1.55 $outputs
# Envelope for both chip selects, including 0..5 ns for the inverted branch.
set_output_delay -clock xsds_ck -max 7.25 [get_ports SDRAM_nCS]
set_output_delay -clock xsds_ck -min -1.55 [get_ports SDRAM_nCS]
if {$buffered} {
    # Raw host reset drives only the asynchronous preset/clear of these
    # pulse catchers. Keep their data paths and every consumer timed.
    set host_reset [get_registers {reset_req}]
    set catchers [get_registers {emu|board_sync|warm_catch[*] ascal|i_reset_meta ascal|i_reset_na}]
    set ddr_first [get_registers {sysmem|ram1_reset_0}]
    set led_src [get_registers {emu|board_sync|led_source[*]}]
    set led_first [get_registers {emu|board_sync|led_meta[*]}]
    if {[get_collection_size $host_reset] != 1 || [get_collection_size $catchers] != 4 ||
        [get_collection_size $ddr_first] != 1 || [get_collection_size $led_src] != 2 ||
        [get_collection_size $led_first] != 2} {error "missing board synchronizer registers"}
    set_false_path -from $host_reset -to $catchers
    # Only the first sampling edge may miss a change of these levels.
    # Bound delivery below one destination period and retain hold checks.
    set_max_delay 12.0 -from $host_reset -to $ddr_first
    set_max_delay 12.0 -from $led_src -to $led_first
    # Give the synth write-address bit extra hold margin into bank A.
    # Use logical names so the constraint follows the RAM across placements.
    set synth_dst1 [get_registers {*|machine|sound|audio|synth|dst3[1]}]
    set synth_bank_a [get_registers {*|machine|sound|audio|synth|regs_a*}]
    if {[get_collection_size $synth_dst1] < 1 || ![get_collection_size $synth_bank_a]} {
        error "missing synth write-address endpoints"
    }
    set_min_delay -from $synth_dst1 -to $synth_bank_a 0.100
    # The template's video measurements cross from the video clock to the CPU
    # clock through one mux. PLL output skew can exceed it, so pad for hold.
    set video_measure [get_registers {*|video_calc|vid_*}]
    set video_readout [get_registers {*|video_calc|dout[*]}]
    if {![get_collection_size $video_measure] || ![get_collection_size $video_readout]} {
        error "missing video measurement registers"
    }
    set_min_delay -from $video_measure -to $video_readout 0.100
    # READ data launched at pin tick n reaches the input FF at the
    # second controller rise (+14.323 ns). The first rise (+3.906 ns)
    # samples the PREVIOUS beat. Check its hold against this launch.
    # No compensating hold exception: every successive beat is timed.
    set_input_delay -clock xsds_ck -max 7.50 $dq
    set_input_delay -clock xsds_ck -min 2.50 $dq
    set pads [get_registers {*|machine|ram|phy|dq_reg[*]}]
    if {[get_collection_size $pads] != 16} {error "expected 16 SDRAM capture registers"}
    set_multicycle_path -setup -end 2 -from $dq -to $pads
    # Selection changes only on a NOP before ACT or REFRESH. The inverted
    # chip-select branch may take an extra 5 ns. Keep ordinary hold timing.
    set_multicycle_path -setup -start 2 -to [get_ports SDRAM_nCS]
    set_multicycle_path -hold -start 1 -to [get_ports SDRAM_nCS]
} else {
    set_input_delay -clock xsds_ck -max 6.90 $dq
    set_input_delay -clock xsds_ck -min 0.00 $dq
}
derive_clock_uncertainty
