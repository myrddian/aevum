/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package mcp

import "core:encoding/json"
import "core:fmt"
import "cons32:simulator/machine"

@(rodata)
GFX_PROFILE_ACTIONS := [?]string{"start", "read", "stop"}

gfx_profile_tool :: proc() -> Tool {
	s := object_schema("action")
	s.properties["action"] = {type = "string", enum_values = GFX_PROFILE_ACTIONS[:]}
	s.properties["back"] = {type = "integer", minimum = 0, maximum = 511}
	s.properties["first"] = {type = "integer", minimum = 0, maximum = 4096}
	s.properties["count"] = {type = "integer", minimum = 1, maximum = 16}
	return {"gfx_profile", "Graphics V2 host capture. Start clears history. Read a captured frame " +
		"(back 0 = latest) and page events and bands by first/count. One and two are schedule estimates. " +
		"Large scalar V2 COPYs include a bandwidth warning. Stop frees history.", s}
}

// V2 issues a 128-byte read per source byte. Flag the worst COPY in the
// entire frame, even when the caller only requests the first page.
copy_warning :: proc(p: machine.Gfx_Profile) -> string {
	if p.config != machine.V2_CONFIG {
		return ""
	}
	worst: machine.Gfx_Work
	for event in p.events {
		if event.work.opcode == 0x33 && event.work.vram > worst.vram {
			worst = event.work
		}
	}
	if worst.vram < 4096 * 129 {
		return ""
	}
	return fmt.tprintf("COPY at list word %d moved %d VRAM bytes. V2 uses 1 of 128 bytes per read (0.78%%). " +
		"For independent bitmap copies, use a managed PP texture or split the update into dirty rectangles.",
		worst.index, worst.vram)
}

call_gfx_profile :: proc(m: ^machine.Machine, call: Reply, args: json.Object) -> bool {
	if _, ok := machine.inspect_gfx2(m); !ok {
		return tool_error(call, "Graphics V2 only")
	}
	action, ok := args["action"].(json.String)
	if !ok || (action != "read" && action != "start" && action != "stop") {
		return tool_error(call, "action must be start, read or stop")
	}
	if action != "read" {
		if len(args) != 1 {
			return tool_error(call, "Only read accepts page arguments")
		}
		if action == "stop" {
			machine.gfx_profile_stop(m)
		} else if !machine.gfx_profile_start(m) {
			return tool_error(call, "Could not allocate capture storage")
		}
		return tool_result(call, struct { active: bool }{action == "start"})
	}
	back, first, count := u32(0), u32(0), u32(16)
	for key, value in args {
		valid := true
		switch key {
		case "action":
		case "back":
			back, valid = unsigned_argument(value, 0, 511)
		case "first":
			first, valid = unsigned_argument(value, 0, 4096)
		case "count":
			count, valid = unsigned_argument(value, 1, 16)
		case:
			valid = false
		}
		if !valid {
			return tool_error(call, "Invalid gfx_profile page argument")
		}
	}
	p, present := machine.gfx_profile_read(m, back)
	if !present {
		return tool_error(call, "Frame unavailable. Start capture before running the workload.")
	}
	defer machine.gfx_profile_release(p)
	page := p
	page.events = p.events[min(int(first), len(p.events)):min(int(first + count), len(p.events))]
	page.bands = p.bands[min(int(first), len(p.bands)):min(int(first + count), len(p.bands))]
	return tool_result(call, struct {
		first, band_count: u32,
		profile: machine.Gfx_Profile,
		warning: string `json:"warning,omitempty"`,
	}{first, u32(len(p.bands)), page, copy_warning(p)})
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
