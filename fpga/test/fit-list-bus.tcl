# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
package require ::quartus::project
load_package flow
if {$argc != 1} {error "supply a fresh build directory"}
set rtl [file normalize [file join [file dirname [info script]] .. processor cons32_list_bus.sv]]
set output [file normalize [lindex $argv 0]]
if {[file exists $output]} {error "build directory already exists: $output"}
file mkdir $output
cd $output
project_new list_bus
set_global_assignment -name FAMILY "Cyclone V"
set_global_assignment -name DEVICE 5CSEBA6U23I7
set_global_assignment -name TOP_LEVEL_ENTITY cons32_list_bus
set_global_assignment -name SYSTEMVERILOG_FILE $rtl
set_global_assignment -name NUM_PARALLEL_PROCESSORS 4
set_location_assignment PIN_V11 -to clk
foreach port {reset advance terminal_edge cpu_* ready lock_wait discard_after_tick timed* critical*
              urgent* normal* deny_* grant selected* list_* owner_channel* command* address* wdata* lanes* waited*} {
    set_instance_assignment -name VIRTUAL_PIN ON -to $port
}
set sdc [open list_bus.sdc w]
puts $sdc {create_clock -name cpu -period 62.5 [get_ports clk]}
puts $sdc {derive_clock_uncertainty}
close $sdc
set_global_assignment -name SDC_FILE list_bus.sdc
export_assignments
execute_flow -compile
project_close
