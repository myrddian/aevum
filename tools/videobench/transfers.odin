/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package videobench

import "core:fmt"
import cpu "cons32:simulator/bindings"
import "cons32:simulator/machine"

// Same rectangles, strides and line endpoints as g2-video.c. Measure a single START
// on the buffered page, without LIBGFX's band splitting or a queue's descriptor fetch.
bench_transfers :: proc() -> bool {
	system: machine.Machine
	if !machine.init(&system) {
		return false
	}
	defer machine.destroy(&system)
	devices := &system.devices[0]
	write_video(devices, cpu.VIDEO_BASE + 0x010, 1) or_return
	write_video(devices, cpu.VIDEO_BASE + RASTER_BUFFER_CONTROL, BUFFER_1024) or_return
	clock: u64
	advance_blank(&system, &clock)
	names := [?]string{"COPY", "FILL", "KEY", "EXPAND", "LINE"}
	sizes := [?][2]u32{{16, 16}, {64, 64}, {320, 240}}
	for size in sizes {
		w, h := size[0], size[1]
		for name, i in names {
			stride := u32(40) if name == "EXPAND" else u32(320)
			registers := [?][2]u32 {
				{BLIT_SRC, cpu.BLIT_SCRATCH_BASE},
				{0x0e0, stride},
				{BLIT_DST, cpu.GFX_BASE},
				{BLIT_SIZE, h << 16 | w},
				{BLIT_COLOR, 7},
				{0x104, (h - 1) << 16 | (w - 1)},
				{BLIT_START, u32(i + 1)},
			}
			for reg in registers {
				write_video(devices, cpu.VIDEO_BASE + reg[0], reg[1]) or_return
			}
			edges := drain(&system) or_return
			if edges == 0 {
				fmt.eprintfln("emulator_1 %s did not start", name)
				return false
			}
			pixels := w if name == "LINE" else w * h
			fmt.printfln("emulator_1 %s %dx%d %d %.6f", name, w, h, edges, f64(pixels) / f64(edges))
		}
	}
	return true
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
