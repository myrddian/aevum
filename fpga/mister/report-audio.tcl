# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# quartus_sta -t report-audio.tcl BUILD_DIRECTORY
# Worst slack for the synth, its related-clock crossings and the entire endpoint.
package require ::quartus::project
if {$argc != 1} {error "supply the fitted compact CONS32 directory"}
cd [lindex $argv 0]
project_open CONS32
create_timing_netlist
read_sdc
update_timing_netlist

set regs(audio) [get_registers {*|machine|audio|*}]
set regs(synth) [get_registers {*|machine|audio|synth|*}]
set regs(bus) [get_registers {*|machine|audio|addr* *|machine|audio|payload*
    *|machine|audio|writing *|machine|audio|commit_word *|machine|audio|clear_probe}]
set regs(reply) [get_registers {*|machine|audio|reply* *|machine|audio|reason*}]
set regs(samples) [get_registers {*|machine|audio|synth_l* *|machine|audio|synth_r* *|machine|audio|synth_send*}]
foreach group [array names regs] {
    if {![get_collection_size $regs($group)]} {error "no registers for $group"}
}
set report [open output_files/audio-paths.tsv w]
puts $report "corner\tcheck\tsource\tdestination\tslack_ns\tlevels\tfrom\tto"
foreach_in_collection op [get_available_operating_conditions] {
    set_operating_conditions $op
    update_timing_netlist
    set corner [get_operating_conditions_info -display_name $op]
    foreach {src dst} {audio audio synth synth bus synth synth reply synth samples} {
        foreach check {setup hold} {
            set paths [get_timing_paths -$check -from $regs($src) -to $regs($dst) -npaths 1]
            if {![get_collection_size $paths]} {error "no $check path from $src to $dst"}
            foreach_in_collection path $paths {
                set slack [get_path_info -slack $path]
                set levels [get_path_info -num_logic_levels $path]
                set from [get_node_info -name [get_path_info -from $path]]
                set to [get_node_info -name [get_path_info -to $path]]
                puts $report "$corner\t$check\t$src\t$dst\t$slack\t$levels\t$from\t$to"
            }
        }
    }
}
close $report
project_close
