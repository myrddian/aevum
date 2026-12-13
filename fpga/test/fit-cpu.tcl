# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# quartus_sh -t fit-cpu.tcl NEW_BUILD_DIRECTORY
package require ::quartus::project
load_package flow

if {$argc != 1} {error "supply a new build directory"}
set rtl [file normalize [file join [file dirname [info script]] .. processor]]
set output [file normalize [lindex $argv 0]]
if {[file exists $output]} {error "build directory already exists: $output"}
file mkdir $output
cd $output
project_new cpu
set_global_assignment -name FAMILY "Cyclone V"
set_global_assignment -name DEVICE 5CSEBA6U23I7
set_global_assignment -name TOP_LEVEL_ENTITY cons32_processor
set_global_assignment -name NUM_PARALLEL_PROCESSORS 4
foreach source [glob -directory $rtl *.sv] {
    set_global_assignment -name SYSTEMVERILOG_FILE $source
}

# Package-style fit. The shared pads are bidirectional. Peripheral pins are auto-placed.
set_location_assignment PIN_V11 -to clk
set constraints [open cpu.sdc w]
puts $constraints {create_clock -name cpu -period 62.5 [get_ports clk]}
puts $constraints {derive_clock_uncertainty}
close $constraints
set_global_assignment -name SDC_FILE cpu.sdc
export_assignments
execute_flow -compile
project_close
