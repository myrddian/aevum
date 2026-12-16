# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# Check whether surface selection reaches an input TRAM write register in the fitted design.
package require ::quartus::project
if {$argc != 1} {error "supply the fitted compact CONS32 directory"}
cd [lindex $argv 0]
project_open CONS32
create_timing_netlist
read_sdc
update_timing_netlist
set tram_src(base) [get_registers {*|machine|gfx|video|graphics|u_pp|bases*}]
set tram_src(slot) [get_registers {*|machine|gfx|video|graphics|u_pp|engine|req_slot*}]
set tram_src(pp) [get_registers {*|machine|gfx|video|graphics|u_pp|*}]
set dst [get_registers {
    *|machine|gfx|video|graphics|u_scratch|input_store|banks|*porta_datain_reg*
    *|machine|gfx|video|graphics|u_scratch|input_store|banks|*porta_we_reg*
}]
set out [open output_files/tram-check.txt w]
puts $out "TRAM data & WE inputs [get_collection_size $dst]"
if {![get_collection_size $dst]} {error "missing TRAM inputs"}
# Timing queries return one witness per group. Other PP control paths are expected.
set failures {}
foreach name {base slot pp} {
    puts $out "$name registers [get_collection_size $tram_src($name)]"
    if {![get_collection_size $tram_src($name)]} {error "missing $name"}
    set paths [get_timing_paths -setup -from $tram_src($name) -to $dst -npaths 1]
    puts $out "$name paths [get_collection_size $paths]"
    if {$name ne "pp" && [get_collection_size $paths]} {lappend failures $name}
    foreach_in_collection path $paths {
        set from [get_node_info -name [get_path_info -from $path]]
        set to [get_node_info -name [get_path_info -to $path]]
        puts $out "[get_path_info -slack $path] $from $to"
    }
}
close $out
project_close
if {[llength $failures]} {error "PP selection reaches TRAM writes via $failures. See output_files/tram-check.txt"}
