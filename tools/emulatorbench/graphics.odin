/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package emulatorbench

import "core:fmt"
import "core:os"
import cpu "aevum:simulator/bindings"
import "aevum:simulator/machine"

// AEVUM_EMULATOR_GRAPHICS picks the device the bench machines have (Graphics V2 Stage 6 ruling
// N10). The default emulator_2 creates ORACLE_CONFIG machines, whose published-frame
// counter is FRAME_PUBLISHED. Any other value is a usage error.
bench_config :: proc() -> (machine.Machine_Config, bool) {
	value := os.get_env("AEVUM_EMULATOR_GRAPHICS", context.temp_allocator)
	switch value {
	case "emulator_1", "v1":
		return machine.EMULATOR_1_CONFIG, true
	case "", "emulator_2", "v2-full":
		return machine.ORACLE_CONFIG, true
	}
	fmt.eprintfln("AEVUM_EMULATOR_GRAPHICS must be emulator_1 or emulator_2, not %q", value)
	return {}, false
}

// The counter that proves a workload is publishing frames: V1 SCENES_PUBLISHED, V2 FRAME_PUBLISHED.
published_count :: proc(system: ^machine.Machine) -> u32 {
	offset := u32(machine.VIDEO_PUBLISHED_OFFSET)
	if is_v2(system.config) {
		offset = machine.VIDEO_GFX_PUBLISHED_OFFSET
	}
	value, _ := machine.video_peek(system, offset)
	return value
}

is_v2 :: proc(config: machine.Machine_Config) -> bool {
	return config.graphics != cpu.GRAPHICS_V1
}

// FRAME_PUBLISHED also counts raster-only HUD updates and uploads. A scene publication
// toggles the scene front index, and a LIBG2 frame the raster front index, since V2 has no scene.
// Observe both once per blank, outside the host timer.
Progress :: struct {
	before, front, scenes: u32,
	raster, flips:         u32,
}

begin_progress :: proc(system: ^machine.Machine) -> Progress {
	progress := Progress{before = published_count(system)}
	if is_v2(system.config) {
		state, _ := machine.inspect_gfx2(system)
		progress.front = state.scene_front
		progress.raster = state.raster_front
	}
	return progress
}

count_scene :: proc(progress: ^Progress, system: ^machine.Machine) {
	if is_v2(system.config) {
		state, _ := machine.inspect_gfx2(system)
		if state.scene_front != progress.front {
			progress.scenes += 1
			progress.front = state.scene_front
		}
		if state.raster_front != progress.raster {
			progress.flips += 1
			progress.raster = state.raster_front
		}
	}
}
