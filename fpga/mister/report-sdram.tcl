# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# quartus_sta -t report-sdram.tcl BUILD_DIRECTORY
package require ::quartus::project
if {$argc != 1} {error "supply the fitted CONS32 build directory"}
cd [lindex $argv 0]
project_open CONS32
create_timing_netlist
read_sdc
update_timing_netlist
set file [open output_files/sdram-pins.tsv w]
puts $file "corner\tdirection\tcheck\tpin\tslack_ns\tfrom\tto"
set missing 0
array set worst {}
set required {xsds_ck}
set internal {}
if {[file exists gfx/v2_review.sv]} {
    # The pin checks end at the I/O registers. Also time both internal
    # routes between these registers and the rest of the controller.
    set internal {reset_address captured_data}
    set sdram_src(reset_address) [get_registers {emu|cold_pipe[2]}]
    set sdram_dst(reset_address) [get_registers {*|machine|ram|SDRAM_A[*]}]
    set sdram_src(captured_data) [get_registers {*|machine|ram|dq_in[*]}]
    set sdram_dst(captured_data) [get_registers {*|machine|ram|low_half[*] *|machine|ram|reply[*]}]
    set guest {}
    foreach_in_collection clk [get_clocks {*|mem_pll|*|divclk}] {
        if {abs([get_clock_info -period $clk] - 31.25) < 0.01} {
            lappend guest [get_clock_info -name $clk]
        }
    }
    if {[llength $guest] != 1} {error "expected one 32 MHz CPU PLL output"}
} else {
    lappend required cons32_cpu
}
foreach clock $required {
    if {[get_collection_size [get_clocks $clock]] != 1} {error "missing generated clock $clock"}
}
set dq [get_ports {SDRAM_DQ[*]}]
set details output_files/sdram-paths.rpt
close [open $details w]
set controls [get_ports {SDRAM_A[*] SDRAM_BA[*] SDRAM_nRAS SDRAM_nCAS SDRAM_nWE SDRAM_nCS}]
set drive [get_ports {SDRAM_DQ[*] SDRAM_A[*] SDRAM_BA[*] SDRAM_nRAS SDRAM_nCAS SDRAM_nWE SDRAM_nCS}]
if {[get_collection_size $dq] != 16 || [get_collection_size $drive] != 35} {error "missing SDRAM signals"}
foreach_in_collection op [get_available_operating_conditions] {
    set_operating_conditions $op
    update_timing_netlist
    set corner [get_operating_conditions_info -display_name $op]
    foreach check {setup hold} {
        foreach group $internal {
            set result [report_timing -$check -from $sdram_src($group) -to $sdram_dst($group) -npaths 1 \
                            -detail full_path -file $details -append]
            lassign $result count slack
            if {!$count} {error "missing $group $check path at $corner"}
            set key "$group/$check"
            if {![info exists worst($key)] || $slack < $worst($key)} {set worst($key) $slack}
        }
        report_timing -$check -from_clock xsds_ck -from $dq -npaths 1 -detail full_path -file $details -append
        report_timing -$check -to_clock xsds_ck -to $dq -npaths 1 -detail full_path -file $details -append
        report_timing -$check -to_clock xsds_ck -to $controls -npaths 1 -detail full_path -file $details -append
    }
    foreach direction {read drive} {
        if {$direction eq "read"} {set ports $dq} else {set ports $drive}
        foreach check {setup hold} {
            foreach_in_collection pin $ports {
                set name [get_port_info -name $pin]
                if {$direction eq "read"} {
                    set paths [get_timing_paths -$check -from [get_ports [list $name]] -from_clock xsds_ck -npaths 1]
                } else {
                    set paths [get_timing_paths -$check -to [get_ports [list $name]] -to_clock xsds_ck -npaths 1]
                }
                if {![get_collection_size $paths]} {
                    puts $file "$corner\t$direction\t$check\t$name\tNO_PATH"
                    incr missing
                    continue
                }
                foreach_in_collection path $paths {
                    set slack [get_path_info -slack $path]
                    set group $direction
                    if {$direction eq "drive" && ![string match {SDRAM_DQ*} $name]} {set group command}
                    set key "$group/$check"
                    if {![info exists worst($key)] || $slack < $worst($key)} {set worst($key) $slack}
                    set from [get_node_info -name [get_path_info -from $path]]
                    set to [get_node_info -name [get_path_info -to $path]]
                    puts $file "$corner\t$direction\t$check\t$name\t$slack\t$from\t$to"
                }
            }
        }
    }
}
close $file
set failed 0
foreach key [lsort [array names worst]] {
    set level info
    if {$worst($key) < 0} {
        set failed 1
        set level critical_warning
    }
    post_message -type $level "SDRAM $key worst slack $worst($key) ns"
}
project_close
if {$missing} {error "$missing pin/corner checks have no path; inspect output_files/sdram-pins.tsv"}
if {$failed} {error "SDRAM timing failed. See output_files/sdram-paths.rpt and output_files/sdram-pins.tsv"}
