/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package mcp

import "core:encoding/json"
import "core:testing"
import "cons32:simulator/machine"

@(private = "file")
capture_sound :: proc(data: rawptr, frame: []byte) -> bool {
	text := cast(^[dynamic]byte)data
	append(text, ..frame)
	return true
}

@(test)
sound_inspect_profiles :: proc(t: ^testing.T) {
	context.allocator = context.temp_allocator
	configs := [?]machine.Machine_Config{machine.EMULATOR_1_CONFIG, machine.EMULATOR_2_MIN_CONFIG, machine.V2_CONFIG}
	for config in configs {
		system: machine.Machine
		if !testing.expect(t, machine.init(&system, config = config)) {
			return
		}
		defer machine.destroy(&system)
		sent: [dynamic]byte
		call := Reply{json.Integer(1), {&sent, capture_sound}}
		testing.expect(t, sound_inspect(&system, call, nil))
		root, err := json.parse_string(string(sent[:]))
		if !testing.expect(t, err == nil) {
			return
		}
		result := root.(json.Object)["result"].(json.Object)
		content, ok := result["structuredContent"].(json.Object)
		if !testing.expect(t, ok) {
			return
		}
		compact := config == machine.V2_CONFIG
		globals := content["globals"].(json.Object)
		testing.expect(t, "sram_data" not_in globals)
		testing.expect(t, ("ramp_status" in globals) == compact)
		testing.expect_value(t, len(content["voices"].(json.Array)), 8)
		channels := content["channels"].(json.Array)
		testing.expect_value(t, len(channels), 12 if compact else 8)
		for row in channels {
			channel := row.(json.Object)
			testing.expect(t, ("length" in channel) != compact)
			testing.expect(t, ("end" in channel) == compact)
			testing.expect(t, ("next_current" in channel) == compact)
			testing.expect(t, ("swap" in channel) == compact)
		}
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
