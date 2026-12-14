# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# quartus_sta -t report-isolation.tcl BUILD_DIRECTORY
# Report the worst direct register path in each direction between devices.
# A register in the machine wrapper terminates a path. No timing exceptions.
package require ::quartus::project
if {$argc != 1} {error "supply the fitted compact CONS32 directory"}
cd [lindex $argv 0]
project_open CONS32
create_timing_netlist
read_sdc
update_timing_netlist

set devices {video audio devices ram interrupts soc boot_video native_file rom_file}
foreach device $devices {
    set regs($device) [get_registers [list "*|machine|$device|*"]]
}
set regs(host) [get_registers {emu|host|*}]
set regs(chip_select) [get_registers {*|machine|ram|SDRAM_nCS*}]
set regs(video_reset) [get_registers {*|machine|video|pipe*}]
set regs(lists) [get_registers {*|machine|soc|port|*sequencer|*}]
set regs(config) [get_registers {*|machine|soc|port|*sequencer|list_base*
    *|machine|soc|port|*sequencer|list_count* *|machine|soc|port|*sequencer|desc_base*
    *|machine|soc|port|*sequencer|desc_count*}]
set regs(ddr) [get_registers {sysmem|fpga_interfaces|f2sdram*}]
set regs(mmio) [get_registers {*|machine|request.*}]
foreach name {cp drain pp blitter copper palette} {
    set regs($name) [get_registers [list "*|machine|video|graphics|u_${name}|*"]]
}
set regs(walker) [get_registers {*|machine|video|graphics|u_cp|cp|executor|*}]
foreach device [array names regs] {
    set count [get_collection_size $regs($device)]
    if {!$count} {error "missing isolation endpoint $device"}
    post_message -type info "Isolation registers $device $count"
}

# Video reply and startup terminate in the wrapper. Only IRQ events may
# go directly from a video register to another device. PCM has a private
# memory client. The host can program RAM but must not drive chip select.
set forbidden(video) {audio devices ram soc boot_video native_file rom_file host chip_select}
set forbidden(video_reset) [concat $devices host chip_select]
set forbidden(audio) {video devices boot_video native_file rom_file host}
set forbidden(devices) {video audio ram native_file rom_file chip_select}
set forbidden(interrupts) {video audio devices ram boot_video native_file rom_file}
foreach sender {host soc native_file rom_file} {
    set forbidden($sender) {chip_select}
}
set forbidden(boot_video) $devices
# Only the registered grant may drive the CPU bus. Replies can supply
# list data, but cannot reach the CPU-only list configuration registers.
set forbidden(lists) {video audio devices ram boot_video native_file rom_file host chip_select ddr}
# An MMIO beat terminates at the controller register. Upload flow control
# must not drive the walker. The issue adapter separates it from consumers.
set forbidden(mmio) {cp drain pp blitter copper palette ddr}
set forbidden(drain) {walker}
set forbidden(walker) {pp blitter}
foreach sender {video audio devices interrupts boot_video} {
    lappend forbidden($sender) config
}
set failed 0
set file [open output_files/isolation.tsv w]
puts $file "corner\tcheck\tsource\tdestination\tresult\tslack_ns\tfrom\tto"
foreach_in_collection op [get_available_operating_conditions] {
    set_operating_conditions $op
    update_timing_netlist
    set corner [get_operating_conditions_info -display_name $op]
    foreach src [concat $devices host video_reset lists mmio drain walker] {
        set targets [concat $devices host chip_select config ddr]
        if {$src in {mmio drain walker}} {set targets $forbidden($src)}
        foreach dst $targets {
            if {$src eq $dst || ($src eq "video_reset" && $dst eq "video")} {continue}
            set blocked [expr {[info exists forbidden($src)] && $dst in $forbidden($src)}]
            foreach check {setup hold} {
                set paths [get_timing_paths -$check -from $regs($src) -to $regs($dst) -npaths 1]
                set key "$corner\t$check\t$src\t$dst"
                if {![get_collection_size $paths]} {
                    puts $file "$key\tNONE\t\t\t"
                    continue
                }
                foreach_in_collection path $paths {
                    set slack [get_path_info -slack $path]
                    set from [get_node_info -name [get_path_info -from $path]]
                    set to [get_node_info -name [get_path_info -to $path]]
                    set result [expr {$blocked ? "UNEXPECTED" : "PATH"}]
                    puts $file "$key\t$result\t$slack\t$from\t$to"
                    if {$blocked} {incr failed}
                }
            }
        }
    }
}
close $file
project_close
if {$failed} {error "$failed unexpected device paths, see output_files/isolation.tsv"}
