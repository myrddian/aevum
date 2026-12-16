# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# Report passing and failing setup paths for the 32 MHz guest clock and for CPU registers alone.
package require ::quartus::project
if {$argc != 1} {error "supply the fitted compact CONS32 directory"}
cd [lindex $argv 0]
project_open CONS32
create_timing_netlist
read_sdc
update_timing_netlist
set cpu [get_registers {*|machine|soc|cpu|*}]
if {![get_collection_size $cpu]} {error "missing CPU registers"}
set guest_clk ""
foreach_in_collection clk [get_clocks {*|mem_pll|*|divclk}] {
    if {abs([get_clock_info -period $clk] - 31.25) < 0.01} {set guest_clk $clk}
}
if {$guest_clk eq ""} {error "expected the 32 MHz guest clock"}
set out [open output_files/guest-delay.tsv w]
puts $out "corner\tgroup\tslack\tlevels\tdata\tfrom\tto"
foreach_in_collection op [get_available_operating_conditions] {
    set corner [get_operating_conditions_info -display_name $op]
    if {![string match "Slow*" $corner]} {continue}
    set_operating_conditions $op
    update_timing_netlist
    foreach unit {domain cpu} {
        if {$unit == "domain"} {
            set paths [get_timing_paths -setup -from_clock $guest_clk -to_clock $guest_clk -npaths 150 -nworst 1]
        } else {
            set paths [get_timing_paths -setup -from $cpu -to $cpu -npaths 100 -nworst 1]
        }
        if {![get_collection_size $paths]} {error "missing $unit setup paths"}
        if {[string match "*-40C*" $corner]} {
            if {$unit == "domain"} {
                report_timing -setup -from_clock $guest_clk -to_clock $guest_clk -npaths 1 \
                    -detail full_path -file output_files/guest-domain.txt
            } else {
                report_timing -setup -from $cpu -to $cpu -npaths 1 \
                    -detail full_path -file output_files/guest-cpu.txt
            }
        }
        foreach_in_collection path $paths {
            set from [get_node_info -name [get_path_info -from $path]]
            set to [get_node_info -name [get_path_info -to $path]]
            set depth [get_path_info -num_logic_levels $path]
            set delay [get_path_info -data_delay $path]
            puts $out "$corner\t$unit\t[get_path_info -slack $path]\t$depth\t$delay\t$from\t$to"
        }
    }
}
close $out
project_close
