# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# After compilation run quartus_sta -t report-units.tcl BUILD_DIRECTORY.
# Name register endpoints explicitly. The CPU multiplier is combinational,
# so search for paths through its pins instead of guessing its endpoints.
package require ::quartus::project
if {$argc != 1} {error "supply the fitted compact CONS32 directory"}
cd [lindex $argv 0]
project_open CONS32
create_timing_netlist
read_sdc
update_timing_netlist
set cpu [get_registers {*|machine|soc|cpu|*}]
set blit [get_registers {*|machine|gfx|video|graphics|u_blitter|*}]
set synth [get_registers {*|machine|sound|audio|*}]
set mult [get_pins {*|machine|soc|cpu|mult|Mult*|*}]
if {![get_collection_size $mult]} {error "missing CPU multiply pins"}
set report [open output_files/units.tsv w]
puts $report "corner\tcheck\tunit\tslack_ns\tlevels\tfrom\tto"
foreach_in_collection op [get_available_operating_conditions] {
    set_operating_conditions $op
    update_timing_netlist
    set corner [get_operating_conditions_info -display_name $op]
    foreach unit {cpu blit audio product blit_in blit_out} {
        foreach check {setup hold} {
            switch $unit {
                cpu {set paths [get_timing_paths -$check -from $cpu -to $cpu -npaths 1]}
                audio {set paths [get_timing_paths -$check -from $synth -to $synth -npaths 1]}
                blit {set paths [get_timing_paths -$check -from $blit -to $blit -npaths 1]}
                blit_in {set paths [get_timing_paths -$check -to $blit -npaths 1]}
                blit_out {set paths [get_timing_paths -$check -from $blit -npaths 1]}
                product {set paths [get_timing_paths -$check -through $mult -npaths 1]}
            }
            if {![get_collection_size $paths]} {error "no $check path for $unit"}
            foreach_in_collection path $paths {
                set slack [get_path_info -slack $path]
                set levels [get_path_info -num_logic_levels $path]
                set from [get_node_info -name [get_path_info -from $path]]
                set to [get_node_info -name [get_path_info -to $path]]
                puts $report "$corner\t$check\t$unit\t$slack\t$levels\t$from\t$to"
            }
        }
    }
}
close $report
project_close
