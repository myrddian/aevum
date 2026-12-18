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
array set hierarchy {video gfx audio sound devices storage interrupts devices|interrupts boot_video devices|boot_video}
foreach device $devices {
    set root $device
    if {[info exists hierarchy($device)]} {set root $hierarchy($device)}
    set regs($device) [get_registers [list "*|machine|$root|*"]]
}
# The old combined device group is now disk. Check SYS and its reply separately.
set regs(sys) [get_registers {*|machine|devices|fifo|* *|machine|devices|*|timer|*
    *|machine|devices|response|* *|machine|devices|mode* *|machine|devices|timer_*}]
lappend devices sys
# cpu_run is a declared CSC input that drives disk and SYS advance.
# Keep the full soc query for reporting. Also query every other register
# individually as a group, so that a faster run-enable path cannot mask a bypass.
set regs(private_cpu) [get_registers {*|machine|soc|cpu|* *|machine|soc|inflight*
    *|machine|soc|discarded* *|machine|soc|merging*
    *|machine|soc|ahead* *|machine|soc|first_beat*}]
set run [get_registers {*|machine|soc|cpu_run}]
# Quartus can replicate cpu_run for fanout. Only that logical register
# and its fitter copies may be outside the private CPU collection.
set residual [remove_from_collection $regs(soc) $regs(private_cpu)]
# Compare node IDs independent of collection order. Fitter replicas can
# appear in reverse order in a wildcard scan and an exact-name lookup.
set expected_ids {}
set residual_ids {}
foreach_in_collection reg $run {lappend expected_ids $reg}
foreach_in_collection reg $residual {lappend residual_ids $reg}
if {![llength $expected_ids] || [lsort $expected_ids] ne [lsort $residual_ids]} {
    error "unclassified CPU register in isolation check (expected $expected_ids, got $residual_ids)"
}
foreach_in_collection reg $run {
    set name [get_node_info -name $reg]
    if {![regexp {[|]cpu_run(~DUPLICATE[0-9]*)?$} $name]} {
        error "unexpected CPU run register $name"
    }
}
set regs(host) [get_registers {emu|host|*}]
# The PSX controller drives SDRAM_nCS from the registered PHY chip bit.
set regs(chip_select) [get_registers {*|machine|ram|SDRAM_nCS* *|machine|ram|phy|chip}]
set regs(video_reset) [get_registers {*|machine|gfx|video|pipe*}]
# Reset may clear the palette's validity bits, but must not drive the
# saved colour RAM through the controller's MMIO or RELEASE decision.
set regs(saved_palette) [get_registers {*|machine|gfx|video|graphics|u_palette|rsaved*}]
set regs(lists) [get_registers {*|machine|csc|*sequencer|*}]
set regs(config) [get_registers {*|machine|csc|*sequencer|list_base*
    *|machine|csc|*sequencer|list_count* *|machine|csc|*sequencer|desc_base*
    *|machine|csc|*sequencer|desc_count*}]
set regs(ddr) [get_registers {sysmem|fpga_interfaces|f2sdram*}]
set regs(mmio) [get_registers {*|machine|csc|mmio_*}]
foreach name {cp drain pp blitter copper palette} {
    set regs($name) [get_registers [list "*|machine|gfx|video|graphics|u_${name}|*"]]
}
set regs(walker) [get_registers {*|machine|gfx|video|graphics|u_cp|cp|executor|*}]
# With local write-back, neither the dirty counter nor the HPS file
# selector may bypass the registered supervisor handoff (build 77).
# The PP receiver terminates CP issue. No engine register may feed
# straight back to the CP through READY, even when the path meets timing.
set regs(pp_engine) [get_registers {*|machine|gfx|video|graphics|u_pp|engine|*}]
set forbidden(cp) {pp_engine}
set forbidden(pp_engine) {cp}
set specific {mmio drain walker private_cpu cp pp_engine}
foreach_in_collection macro [get_all_global_assignments -name VERILOG_MACRO] {
    if {[lindex $macro 2] ne "CONS32_SPLIT_NATIVE=1"} {continue}
    set regs(dirty_rows) [get_registers {*|machine|soc|cpu|datapath|local_data.cache|dirty_rows*}]
    set regs(copy_data) [get_registers {*|machine|csc|copy_data*}]
    set regs(ioctl_index) [get_registers {*|host|ioctl_index*}]
    set forbidden(dirty_rows) {copy_data}
    set forbidden(ioctl_index) {dirty_rows}
    # Falling-edge opcode RAM can supply a target, never a same-cycle
    # bus command, cancellation or I-cache update.
    set regs(target_ram) [get_registers {*|machine|soc|cpu|dispatch_unit|dispatch_store*}]
    set regs(cpu_bus) [get_registers {*|machine|soc|cpu|bus_unit|*}]
    set regs(icache) [get_registers {*|machine|soc|cpu|fetch_unit|cached.cache|*}]
    set forbidden(target_ram) {cpu_bus icache}
    lappend specific dirty_rows ioctl_index target_ram
    break
}
foreach device [array names regs] {
    set count [get_collection_size $regs($device)]
    if {!$count} {error "missing isolation endpoint $device"}
    post_message -type info "Isolation registers $device $count"
}

# Video reply and startup terminate in the wrapper. Only IRQ events may
# go directly from a video register to another device. PCM has a private
# memory client. The host can program RAM but must not drive chip select.
set forbidden(video) {audio sys devices ram soc boot_video native_file rom_file host chip_select}
set forbidden(sys) {video audio devices ram soc native_file rom_file host chip_select}
set forbidden(video_reset) [concat $devices host chip_select saved_palette ddr]
set forbidden(audio) {video sys devices soc boot_video native_file rom_file host}
set forbidden(devices) {video sys soc audio ram native_file rom_file chip_select}
set forbidden(interrupts) {video audio devices ram soc boot_video native_file rom_file}
foreach sender {host soc native_file rom_file} {
    set forbidden($sender) {chip_select}
}
set forbidden(boot_video) $devices
lappend forbidden(soc) audio video
set forbidden(private_cpu) {audio video devices sys interrupts boot_video}
# Only the registered grant may drive the CPU bus. Replies can supply
# list data, but cannot reach the CPU-only list configuration registers.
set forbidden(lists) {video sys audio devices ram boot_video native_file rom_file host chip_select ddr}
# An MMIO beat terminates at the controller register. Upload flow control
# must not drive the walker. The issue adapter separates it from consumers.
set forbidden(mmio) {cp drain pp blitter copper palette ddr}
set forbidden(drain) {walker}
set forbidden(walker) {pp blitter}
foreach sender {video audio devices sys interrupts boot_video} {
    lappend forbidden($sender) config
}
set failed 0
set file [open output_files/isolation.tsv w]
puts $file "corner\tcheck\tsource\tdestination\tresult\tslack_ns\tfrom\tto"
foreach_in_collection op [get_available_operating_conditions] {
    set_operating_conditions $op
    update_timing_netlist
    set corner [get_operating_conditions_info -display_name $op]
    foreach src [concat $devices host video_reset lists $specific] {
        set targets [concat $devices host chip_select config ddr]
        if {$src eq "video_reset"} {lappend targets saved_palette}
        if {$src in $specific} {set targets $forbidden($src)}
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
