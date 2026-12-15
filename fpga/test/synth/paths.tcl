# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
project_open synth
create_timing_netlist
read_sdc
update_timing_netlist
foreach corner [get_available_operating_conditions] {
    set_operating_conditions $corner
    update_timing_netlist
    foreach kind {setup hold} {
        set f [open "$kind-$corner.tsv" w]
        foreach_in_collection p [get_timing_paths -$kind -npaths 1000 -nworst 1] {
            puts $f "[get_path_info -slack $p]\t[get_node_info -name [get_path_info -from $p]]\t[get_node_info -name [get_path_info -to $p]]"
        }
        close $f
        report_timing -$kind -npaths 3 -detail full_path -file "$kind-$corner.rpt"
    }
}
delete_timing_netlist
project_close
