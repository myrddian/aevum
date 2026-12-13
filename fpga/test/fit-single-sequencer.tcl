# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
package require ::quartus::project
load_package flow
if {$argc != 1} {error "supply a fresh build directory"}
set rtl [file normalize [file join [file dirname [info script]] .. io]]
set output [file normalize [lindex $argv 0]]
if {[file exists $output]} {error "build directory already exists: $output"}
file mkdir $output
cd $output
project_new single_sequencer
set_global_assignment -name FAMILY "Cyclone V"
set_global_assignment -name DEVICE 5CSEBA6U23I7
set_global_assignment -name TOP_LEVEL_ENTITY cons32_single_cpu_port
set_global_assignment -name NUM_PARALLEL_PROCESSORS 2
set_global_assignment -name SYSTEMVERILOG_FILE [file join $rtl cons32_single_dma.sv]
set_global_assignment -name SYSTEMVERILOG_FILE [file join $rtl cons32_single_sequencer.sv]
set_global_assignment -name SYSTEMVERILOG_FILE [file join $rtl .. processor cons32_single_cpu_port.sv]
set_location_assignment PIN_V11 -to clk
foreach port {reset advance terminal_edge cpu_busy_next ready bus_fault next_edge prefetch_hold cpu_command cpu_waited cpu_address
              cpu_data rdata cpu_lanes list_owner cpu_hold cpu_ready cpu_error refusal cpu_rdata address wdata
              command waited lanes} {
    set_instance_assignment -name VIRTUAL_PIN ON -to $port
}
set sdc [open single_sequencer.sdc w]
# Same 35 ns standalone constraint as the Minimig Copper reference.
puts $sdc {create_clock -name clk -period 35.000 [get_ports clk]}
puts $sdc {derive_clock_uncertainty}
close $sdc
set_global_assignment -name SDC_FILE single_sequencer.sdc
export_assignments
execute_flow -compile
project_close
