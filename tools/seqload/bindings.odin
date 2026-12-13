/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package seqload

foreign import experiment "../../build/libseqload.a"

Result :: struct {
	native, issues, jobs, missed, p99, worst, writes, latest: u32,
	reads, priority, displaced, held, timed, late_refresh, max_age, active, corrected: u32,
}

foreign experiment {
	cons32_seqload_run :: proc "c" (
		state: rawptr, ram, rom: ^u8, bytes: u32, devices: ^u8, mode, gap, lead, guard: u32,
		result: ^Result,
	) -> u32 ---
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
