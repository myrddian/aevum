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
set guest_q [get_pins -compatibility_mode {*|ram|cpu_clk*|q}]
create_generated_clock -name cons32_cpu -source $pll_out -divide_by 8 $guest_q
set buffered [file exists gfx/v2_review.sv]
if {$buffered} {
    create_generated_clock -name xsds_ck -source $pll_out -invert [get_ports SDRAM_CLK]
} else {
    create_generated_clock -name xsds_ck -source $pll_out -divide_by 1 [get_ports SDRAM_CLK]
}

# The template's demo PLL clock group does not match emu|mem_pll.
# CPU, video, forwarded SDRAM and the core reference remain related.
set_clock_groups -asynchronous \
    -group [get_clocks {*|mem_pll|*|divclk cons32_cpu xsds_ck}] \
    -group [get_clocks {pll_hdmi|*|divclk pll_audio|*|divclk spi_sck hdmi_sck *|h2f_user0_clk FPGA_CLK1_50 FPGA_CLK3_50}]

# AS4C32M16SB-7, CL3. Assumed one-way board flight 0..0.75 ns, including connector.
# Output delays use data minus clock flight. Reads include clock plus data flight.
set dq [get_ports {SDRAM_DQ[*]}]
set outputs [get_ports {SDRAM_A[*] SDRAM_BA[*] SDRAM_nRAS SDRAM_nCAS SDRAM_nWE SDRAM_DQ[*]}]
set_output_delay -clock xsds_ck -max 2.25 $outputs
set_output_delay -clock xsds_ck -min -1.55 $outputs
# Envelope for both chip selects, including 0..5 ns for the inverted branch.
set_output_delay -clock xsds_ck -max 7.25 [get_ports SDRAM_nCS]
set_output_delay -clock xsds_ck -min -1.55 [get_ports SDRAM_nCS]
set_input_delay -clock xsds_ck -max 6.90 $dq
if {$buffered} {
    # CL3 data is captured on the second rising controller edge after the chip
    # launches it (1.5 clocks). Keep the hold check against the NEXT beat.
    # AS4C32M16SB-7 table 16, tOH >= 2.5 ns, board minimum flight is zero.
    set_input_delay -clock xsds_ck -min 2.50 $dq
    set_multicycle_path -setup -end 2 -from $dq
    # nCS is selected during NOP and stays selected through ACT or refresh.
    # The ordinary same-edge hold requirement still applies on changes.
    set_multicycle_path -setup -start 2 -to [get_ports SDRAM_nCS]
    set_multicycle_path -hold -start 1 -to [get_ports SDRAM_nCS]
} else {
    set_input_delay -clock xsds_ck -min 0.00 $dq
}
derive_clock_uncertainty
