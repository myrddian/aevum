# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
package require ::quartus::project
load_package flow
if {$argc != 2} {error "supply a new build directory and a MiSTer template directory"}
set rtl [file normalize [file join [file dirname [info script]] .. memory]]
set output [file normalize [lindex $argv 0]]
set board [open [file join [lindex $argv 1] sys sys.tcl] r]
if {[file exists $output]} {error "build directory already exists: $output"}
file mkdir $output
cd $output
project_new ram
set_global_assignment -name FAMILY "Cyclone V"
set_global_assignment -name DEVICE 5CSEBA6U23I7
set_global_assignment -name TOP_LEVEL_ENTITY cons32_sdram
set_global_assignment -name NUM_PARALLEL_PROCESSORS 4
foreach source [glob -directory $rtl *.sv] {set_global_assignment -name SYSTEMVERILOG_FILE $source}
set_location_assignment PIN_V11 -to clk_mem
set count 0
while {[gets $board line] >= 0} {
    if {[regexp {^set_location_assignment (PIN_[A-Z0-9]+) -to (SDRAM_\S+)\s*$} [string trim $line] -> pin port]} {
        if {$port in {SDRAM_CKE SDRAM_DQMH SDRAM_DQML}} {continue}
        set_location_assignment $pin -to $port
        incr count
    }
}
close $board
if {$count != 36} {error "expected 36 SDRAM signals, found $count"}
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to SDRAM_*
foreach port {cpu_reset host_hold command* address* wdata* lanes* cpu_clk initialized ready error rdata* power_reset} {
    set_instance_assignment -name VIRTUAL_PIN ON -to $port
}
set constraints [open ram.sdc w]
puts $constraints {create_clock -name mem -period 7.8125 [get_ports clk_mem]}
puts $constraints {create_generated_clock -name cpu -source [get_ports clk_mem] -divide_by 8 \
    [get_pins {cpu_clk~reg0|q}]}
puts $constraints {derive_clock_uncertainty}
close $constraints
set_global_assignment -name SDC_FILE ram.sdc
export_assignments
execute_flow -compile
project_close
