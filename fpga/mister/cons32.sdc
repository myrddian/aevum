# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
derive_pll_clocks
set pll_out {}
foreach_in_collection clk [get_clocks {*|mem_pll|*|divclk}] {
    if {abs([get_clock_info -period $clk] - 7.8125) < 0.01} {
        set pll_out [get_clock_info -targets $clk]
    }
}
if {[get_collection_size $pll_out] != 1} {error "could not identify the fitted 128 MHz PLL output"}
set buffered [file exists gfx/v2_review.sv]
set core_clocks {*|mem_pll|*|divclk xsds_ck}
if {!$buffered} {
    set guest_q [get_pins -compatibility_mode {*|ram|cpu_clk*|q}]
    create_generated_clock -name cons32_cpu -source $pll_out -divide_by 8 $guest_q
    lappend core_clocks cons32_cpu
}
if {$buffered} {
    # Trace both the divider's clock-to-Q and its route to the external pin.
    set pin_q [get_pins -compatibility_mode {*|ram|pin_clock*|q}]
    if {[get_collection_size $pin_q] != 1} {error "missing unique SDRAM clock output register"}
    create_generated_clock -name xsds_div -source $pll_out -divide_by 2 $pin_q
    create_generated_clock -name xsds_ck -source $pin_q -divide_by 1 [get_ports SDRAM_CLK]
    lappend core_clocks xsds_div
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
    # The CPU samples on phases 2 and 6. Only odd memory ticks can update these
    # reply registers. TimeQuest rounds two 7.8125 ns ticks to 15.624 ns
    # and places the falling CPU edge at 15.625 ns. Bound this transfer
    # by one 128 MHz period, rounded down. Keep the default hold check.
    set reply_src [get_registers {*|machine|ram|accepted *|machine|ram|accepted~* *|machine|ram|reply[*]*}]
    set reply_dst [get_registers {*|machine|ram|ack *|machine|ram|ack~* *|machine|ram|response[*]*}]
    if {[get_collection_size $reply_src] < 33 || [get_collection_size $reply_dst] < 33} {
        error "missing compact RAM acknowledgement or response register"
    }
    set_max_delay 7.812 -from $reply_src -to $reply_dst
    # CL2 tAC <= 6 ns plus round trip. The pin FF is enabled only on
    # even ticks, capturing each beat one full SDRAM period after launch.
    set_input_delay -clock xsds_ck -max 7.50 $dq
    set_input_delay -clock xsds_ck -min 2.50 $dq
    set_multicycle_path -setup -end 2 -from $dq
    set_multicycle_path -hold -end 1 -from $dq
    # Output FFs change only on the odd tick following the sampling edge.
    # nCS is selected one full SDRAM cycle before the other outputs.
    set_multicycle_path -hold -start 1 -to $outputs
    set_multicycle_path -setup -start 3 -to [get_ports SDRAM_nCS]
    set_multicycle_path -hold -start 3 -to [get_ports SDRAM_nCS]
} else {
    set_input_delay -clock xsds_ck -max 6.90 $dq
    set_input_delay -clock xsds_ck -min 0.00 $dq
}
derive_clock_uncertainty

if {$buffered} {
    # Reserve 0.612 ns of the 7.812 ns memory tick for routing variation
    # on the fabric side of the SDRAM I/O registers. Keep the existing
    # pin timing, clock relationships and hold checks.
    set cold_src [get_registers {emu|cold_pipe[2]}]
    set addr_dst [get_registers {*|machine|ram|SDRAM_A[*]}]
    set dq_src [get_registers {*|machine|ram|dq_in[*]}]
    set data_dst [get_registers {*|machine|ram|low_half[*] *|machine|ram|reply[*]}]
    if {[get_collection_size $cold_src] != 1 || [get_collection_size $addr_dst] < 13 ||
        [get_collection_size $dq_src] != 16 || [get_collection_size $data_dst] < 48} {
        error "Missing SDRAM margin targets"
    }
    set_max_delay 7.2 -from $cold_src -to $addr_dst
    set_max_delay 7.2 -from $dq_src -to $data_dst
}
