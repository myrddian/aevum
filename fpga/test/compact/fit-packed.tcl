# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# Independent register-to-register experiment. Never use this project
# as a MiSTer image or infer the timing of the PP from a standalone lane.
package require ::quartus::project
load_package flow
if {$argc != 2} {error "supply a fresh build directory and family 0..3"}
set rtl [file normalize [file dirname [info script]]]
set output [file normalize [lindex $argv 0]]
set family [lindex $argv 1]
if {$family ni {0 1 2 3}} {error "unknown family"}
if {[file exists $output]} {error "build directory exists: $output"}
file mkdir $output
cd $output
project_new packed_lane
set_global_assignment -name FAMILY "Cyclone V"
set_global_assignment -name DEVICE 5CSEBA6U23I7
set_global_assignment -name TOP_LEVEL_ENTITY packed_lane
set_global_assignment -name SYSTEMVERILOG_FILE [file join $rtl packed_probe.sv]
set_global_assignment -name SYSTEMVERILOG_FILE [file join $rtl packed_lane.sv]
set_parameter -name FAMILY $family
set_global_assignment -name NUM_PARALLEL_PROCESSORS 2
set_location_assignment PIN_V11 -to clk
foreach port {operands* control* result*} {
    set_instance_assignment -name VIRTUAL_PIN ON -to $port
}
set sdc [open packed_lane.sdc w]
puts $sdc {create_clock -name gfx -period 15.625 [get_ports clk]}
puts $sdc {derive_clock_uncertainty}
close $sdc
set_global_assignment -name SDC_FILE packed_lane.sdc
export_assignments
execute_flow -compile
project_close
