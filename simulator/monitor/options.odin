/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package monitor

import "core:fmt"
import "core:io"
import "cons32:simulator/machine"
import cpu "cons32:simulator/bindings"

Options :: struct {
	program, native_program, restore, save, rom: string,
	frame, wav, disk, disk_out, text, profile, hotspots, symbols: string,
	// --mmu FILE: the protected profile with these native handlers, such as stack-v6-mmu.
	mmu_handlers: string,
	disk_slots: machine.Disk_Slot_Paths, // --disk N=FILE for the I/O adapter's slots 1-9
	clocks, max_clocks, vblanks, ram_bytes:     u32,
	// The Graphics V2 timeline exports (--gfx-timeline, --gfx-timeline-detail, --gfx-timeline-event).
	gfx_timeline, gfx_timeline_detail, gfx_profile, tram_trace: string,
	gfx_timeline_event: u32,
	tram_ways: u32,
	has_timeline_event: bool,
	trace_kind: string,
	explicit_clocks, trace_micro, volatile_disk, sequencer_state: bool,
	// The graphics selection and sizes (--graphics and its four size options). config_explicit is
	// set when --graphics was given, which restore reads (Stage 6 ruling N3).
	config:          machine.Machine_Config,
	config_explicit: bool,
}

parse_options :: proc(args: []string) -> (Options, string) {
	options := Options{clocks = machine.MAX_CLOCKS, ram_bytes = cpu.RAM_BYTES}
	explicit_ram := false
	config_parse: machine.Config_Parse
	index := 0
	for index < len(args) {
		arg := args[index]
		index += 1
		switch arg {
		case "--clocks", "--max-clocks", "--vblanks":
			if message := set_budget(&options, arg, args[index:]); message != "" {
				return {}, message
			}
		case "--ram-mib":
			if explicit_ram || index == len(args) {
				return {}, "Expected one RAM size"
			}
			value, ok := machine.parse_ram_mib(args[index])
			if !ok {
				return {}, "RAM size must be a whole number of MiB from 16 to 256"
			}
			options.ram_bytes = value
			explicit_ram = true
		case "--graphics", "--tram-input-kib", "--tram-map-kib", "--tram-output-kib", "--vram-mib":
			if message := config_argument(&config_parse, arg, args[index:]); message != "" {
				return {}, message
			}
		case "--tram-ways":
			if options.tram_ways != 0 || index == len(args) {
				return {}, "Expected one --tram-ways value"
			}
			options.tram_ways = machine.parse_tram_ways(args[index])
			if options.tram_ways == 0 {
				return {}, "--tram-ways takes 1 or 2"
			}
		case "--gfx-timeline-event":
			if message := set_timeline_event(&options, args[index:]); message != "" {
				return {}, message
			}
		case "--disk-volatile":
			if options.volatile_disk {
				return {}, "Duplicate --disk-volatile"
			}
			options.volatile_disk = true
			continue
		case "--sequencer-state":
			options.sequencer_state = true
			continue
		case "--trace-micro":
			options.trace_micro = true
			continue
		case "--rom", "--restore", "--save", "--native", "--frame", "--wav", "--disk", "--disk-ro", "--disk-out",
		     "--text", "--profile", "--hotspots", "--symbols", "--gfx-timeline", "--mmu",
		     "--gfx-profile", "--tram-trace", "--bank-trace", "--refill-trace", "--gfx-timeline-detail":
			if index == len(args) || args[index] == "" {
				return {}, "Expected a non-empty file path"
			}
			if (arg == "--hotspots" || arg == "--symbols") && args[index][0] == '-' {
				return {}, "Expected a file path"
			}
			if !set_file_option(&options, arg, args[index]) {
				return {}, "Duplicate file option"
			}
		case:
			if arg == "" {
				return {}, "Image path must be non-empty"
			}
			if arg[0] == '-' || options.program != "" {
				return {}, "Unexpected monitor argument"
			}
			options.program = arg
			continue
		}
		index += 1
	}
	return finish_options(options, config_parse, explicit_ram)
}

set_budget :: proc(options: ^Options, arg: string, rest: []string) -> string {
	switch arg {
	case "--clocks":
		if options.explicit_clocks || len(rest) == 0 {
			return "Expected one clock budget"
		}
		value, message := parse_clock_budget(rest[0])
		if message != "" {
			return message
		}
		options.clocks = value
		options.explicit_clocks = true
	case "--max-clocks":
		if options.max_clocks != 0 || len(rest) == 0 {
			return "Expected one maximum clock budget"
		}
		value, message := parse_max_clocks(rest[0])
		if message != "" {
			return message
		}
		options.max_clocks = value
	case "--vblanks":
		if options.vblanks != 0 || len(rest) == 0 {
			return "Expected one vblank count"
		}
		value, ok := parse_vblanks(rest[0])
		if !ok {
			return "Vblank count must be an integer from 1 to 100000"
		}
		options.vblanks = value
	}
	return ""
}

finish_options :: proc(parsed: Options, config_parse: machine.Config_Parse, explicit_ram: bool) -> (Options, string) {
	options := parsed
	config, message := machine.config_finish(config_parse)
	if message != "" {
		return {}, message
	}
	if options.tram_ways != 0 && (config.graphics != cpu.GRAPHICS_V2 || options.restore != "") {
		return {}, "--tram-ways requires a fresh --graphics emulator_2 machine"
	}
	if config == machine.V2_CONFIG && options.restore == "" && options.save != "" {
		return {}, "Snapshot v20 requires --graphics emulator_1 or --graphics emulator_2"
	}
	options.config = config
	if !explicit_ram && config == machine.V2_CONFIG && options.restore == "" {
		options.ram_bytes = machine.V2_RAM_BYTES
	}
	options.config_explicit = machine.config_explicit(config_parse)
	return validate_options(options)
}

// Reads the ordinal of --gfx-timeline-event, the first of rest, or returns the usage message.
set_timeline_event :: proc(options: ^Options, rest: []string) -> string {
	if options.has_timeline_event || len(rest) == 0 {
		return "Expected one --gfx-timeline-event ordinal"
	}
	value, ok := parse_timeline_event(rest[0])
	if !ok {
		return "--gfx-timeline-event takes an event ordinal from 0 to 4098"
	}
	options.gfx_timeline_event, options.has_timeline_event = value, true
	return ""
}

// Forwards one configuration option and its value, the first of rest, to the shared parser.
config_argument :: proc(parse: ^machine.Config_Parse, name: string, rest: []string) -> string {
	if len(rest) == 0 {
		return fmt.tprintf("%s needs a value", name)
	}
	return machine.config_option(parse, name, rest[0])
}

validate_options :: proc(options: Options) -> (Options, string) {
	options := options
	if options.tram_trace != "" && options.tram_trace == options.gfx_profile {
		return {}, "Use separate paths for TRAM traces and --gfx-profile"
	}
	if message := timeline_options_error(options); message != "" {
		return {}, message
	}
	if options.hotspots != "" && options.hotspots == options.profile {
		return {}, "--hotspots and --profile need separate output files"
	}
	if options.volatile_disk && (options.disk == "" || options.disk_out != "") {
		return {}, "--disk-volatile needs --disk and cannot be combined with --disk-out"
	}
	if options.max_clocks != 0 && options.explicit_clocks {
		return {}, "Use either --clocks or --max-clocks, not both"
	}
	if options.vblanks != 0 && (options.max_clocks != 0 || options.explicit_clocks) {
		return {}, "--vblanks cannot be combined with --clocks or --max-clocks"
	}
	if options.restore != "" &&
	   (options.program != "" || options.native_program != "" || options.rom != "" || options.disk != "") {
		return {}, "Restore supplies its own microprogram, ROM and disk"
	}
	if options.program != "" && options.native_program != "" {
		return {}, "Specify one microprogram or native image"
	}
	if message := protected_options_error(&options); message != "" {
		return {}, message
	}
	if (options.profile != "" || options.hotspots != "") && options.max_clocks == 0 && options.vblanks == 0 &&
	   !options.explicit_clocks && !options.trace_micro {
		options.max_clocks = max(u32)
	}
	return options, ""
}

set_file_option :: proc(options: ^Options, arg, path: string) -> bool {
	slot := &options.rom
	switch arg {
	case "--restore":
		slot = &options.restore
	case "--save":
		slot = &options.save
	case "--native":
		slot = &options.native_program
	case "--mmu":
		slot = &options.mmu_handlers
	case "--frame":
		slot = &options.frame
	case "--wav":
		slot = &options.wav
	case "--disk", "--disk-ro":
		return machine.disk_option(&options.disk, &options.disk_slots, path, arg == "--disk-ro")
	case "--disk-out":
		slot = &options.disk_out
	case "--text":
		slot = &options.text
	case "--profile":
		slot = &options.profile
	case "--symbols":
		slot = &options.symbols
	case "--hotspots":
		slot = &options.hotspots
	case "--tram-trace", "--bank-trace", "--refill-trace":
		options.trace_kind = arg
		slot = &options.tram_trace
	case "--gfx-profile":
		slot = &options.gfx_profile
	case "--gfx-timeline":
		slot = &options.gfx_timeline
	case "--gfx-timeline-detail":
		slot = &options.gfx_timeline_detail
	}
	if slot^ != "" {
		return false
	}
	slot^ = path
	return true
}

// Parses a --max-clocks budget, 1 to 4294967295, or returns the usage message.
parse_max_clocks :: proc(arg: string) -> (u32, string) {
	value: u64
	for digit in arg {
		if digit < '0' || digit > '9' {
			return 0, "Invalid maximum clock budget"
		}
		value = value * 10 + u64(digit - '0')
		if value > 4294967295 {
			return 0, "Maximum clock budget must be at most 4294967295"
		}
	}
	if value == 0 {
		return 0, "Maximum clock budget must be positive"
	}
	return u32(value), ""
}

// Parses a --clocks budget, 1 to MAX_CLOCKS, or returns the usage message.
parse_clock_budget :: proc(arg: string) -> (u32, string) {
	value: u32
	for digit in arg {
		if digit < '0' || digit > '9' {
			return 0, "Invalid clock budget"
		}
		value = value * 10 + u32(digit - '0')
		if value > machine.MAX_CLOCKS {
			return 0, "Clock budget must be at most 4096"
		}
	}
	if value == 0 {
		return 0, "Clock budget must be positive"
	}
	return value, ""
}

parse_vblanks :: proc(arg: string) -> (u32, bool) {
	value: u32
	for digit in arg {
		if digit < '0' || digit > '9' {
			return 0, false
		}
		value = value * 10 + u32(digit - '0')
		if value > machine.MAX_VBLANKS {
			return 0, false
		}
	}
	return value, value != 0
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
