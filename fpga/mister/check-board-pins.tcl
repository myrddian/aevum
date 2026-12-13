# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# quartus_sh -t check-board-pins.tcl BUILD_DIRECTORY
package require ::quartus::project
load_package report
if {$argc != 1} {error "supply the fitted MiSTer build directory"}
cd [lindex $argv 0]
# The pinned Template.qsf sources these two board pin maps.
set board [dict create]
foreach path {sys/sys.tcl sys/sys_analog.tcl} {
    set f [open $path r]
    while {[gets $f line] >= 0} {
        if {[regexp {^\s*set_location_assignment\s+PIN_(\w+)\s+-to\s+(\S+)} $line -> pad pin]} {
            dict set board $pin $pad
        }
    }
    close $f
}
set f [open output_files/CONS32.fit.summary r]
set summary [read $f]
close $f
if {![regexp -line {^Total virtual pins\s*:\s*0\s*$} $summary]} {
    error "the board fit must report zero virtual pins"
}
if {![regexp -line {^Total pins\s*:\s*([0-9]+)\s*/} $summary -> total]} {
    error "missing fitted pin count"
}
project_open CONS32
load_report
set checked 0
foreach table {{Input Pins} {Output Pins} {Bidir Pins}} {
    set id [get_report_panel_id "Fitter||Resource Section||$table"]
    if {$id < 0} {error "missing $table in the fitter report"}
    set rows [get_number_of_rows -id $id]
    for {set row 1} {$row < $rows} {incr row} {
        set pin [get_report_panel_data -id $id -row $row -col 0]
        set pad [get_report_panel_data -id $id -row $row -col 1]
        if {![dict exists $board $pin] || [dict get $board $pin] ne $pad} {
            error "unexpected board port or location: $pin at $pad"
        }
        incr checked
    }
}
if {$checked != $total} {error "checked $checked of $total fitted pins"}
puts "Verified $checked MiSTer board pins and zero virtual pins."
unload_report
project_close
