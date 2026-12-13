# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
package require ::quartus::project
load_package flow
if {$argc < 2 || $argc > 3} {error "usage: fit-single-soc.tcl NEW_BUILD_DIRECTORY WITH_COPY ?WITH_WAIT?"}
set fpga [file normalize [file join [file dirname [info script]] ..]]
set output [file normalize [lindex $argv 0]]
set copy [lindex $argv 1]
if {$copy ni {0 1} || [file exists $output]} {error "supply a fresh directory and 0 or 1"}
file mkdir $output
cd $output
project_new soc
set_global_assignment -name FAMILY "Cyclone V"
set_global_assignment -name DEVICE 5CSEBA6U23I7
set_global_assignment -name TOP_LEVEL_ENTITY cons32_single_soc
set_global_assignment -name NUM_PARALLEL_PROCESSORS 2
set_global_assignment -name SEED 1
set_parameter -name WITH_COPY $copy
set wait_enabled 0
if {$argc == 3} {set wait_enabled [lindex $argv 2]}
if {$wait_enabled ni {0 1}} {error "WITH_WAIT must be 0 or 1"}
set_parameter -name WITH_WAIT $wait_enabled
foreach source [glob -directory [file join $fpga processor] *.sv] {
    set_global_assignment -name SYSTEMVERILOG_FILE $source
}
foreach source {io/cons32_single_dma.sv io/cons32_single_sequencer.sv mister/cons32_download.sv} {
    set_global_assignment -name SYSTEMVERILOG_FILE [file join $fpga $source]
}
set_location_assignment PIN_V11 -to clk
foreach port {reset cold irq download wr file_address file_data loaded phase address wdata command waited
              lanes rdata ready bus_fault bus_refusal} {
    set_instance_assignment -name VIRTUAL_PIN ON -to $port
}
set sdc [open soc.sdc w]
puts $sdc {create_clock -name clk -period 62.500 [get_ports clk]}
puts $sdc {derive_clock_uncertainty}
close $sdc
set_global_assignment -name SDC_FILE soc.sdc
export_assignments
execute_flow -compile
project_close
