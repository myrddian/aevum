# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# One failing path per endpoint per check at each corner, across all clocks.
package require ::quartus::project
if {$argc != 1} {error "supply the fitted CONS32 directory"}
cd [lindex $argv 0]
project_open CONS32
create_timing_netlist
read_sdc
update_timing_netlist

proc clock_name {id} {
    if {$id eq "" || $id == -1} {return ""}
    return [get_clock_info -name $id]
}
set f [open output_files/violations.tsv w]
puts $f "corner\tcheck\tslack_ns\tlevels\tdata_ns\tlaunch\tlatch\tfrom\tto"
foreach_in_collection op [get_available_operating_conditions] {
    set_operating_conditions $op
    update_timing_netlist
    set corner [get_operating_conditions_info -display_name $op]
    foreach check {setup hold recovery removal} {
        set paths [get_timing_paths -$check -less_than_slack 0 -npaths 0 -nworst 1]
        post_message -type info "$corner $check failing endpoints [get_collection_size $paths]"
        foreach_in_collection path $paths {
            set from [get_node_info -name [get_path_info -from $path]]
            set to [get_node_info -name [get_path_info -to $path]]
            set launch [clock_name [get_path_info -from_clock $path]]
            set latch [clock_name [get_path_info -to_clock $path]]
            set slack [get_path_info -slack $path]
            set levels [get_path_info -num_logic_levels $path]
            set delay [get_path_info -data_delay $path]
            puts $f "$corner\t$check\t$slack\t$levels\t$delay\t$launch\t$latch\t$from\t$to"
        }
        flush $f
    }
}
close $f
project_close
