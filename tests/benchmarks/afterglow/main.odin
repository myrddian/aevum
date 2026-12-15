/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package afterglow

import "core:fmt"
import "core:os"
import "core:slice"
import "cons32:simulator/machine"

REFRESHES :: 180 * 60
AUDIO_PER_BLANK :: machine.SAMPLE_RATE / 60

peek :: proc(system: ^machine.Machine, offset: u32) -> u32 {
	value, ok := machine.video_peek(system, offset)
	assert(ok)
	return value
}

advance :: proc(system: ^machine.Machine, samples: []i16) -> bool {
	result, ok := machine.run_vblanks(system, 1)
	return ok && result.state.phase != .Halted && result.state.fault == .None &&
	       machine.read_audio(system, samples) == AUDIO_PER_BLANK
}

playing :: proc(system: ^machine.Machine) -> bool {
	control, ok := machine.sound_peek(system, machine.SOUND_CHANNEL_BASE + 0x1c)
	return ok && control & 1 != 0
}

// Drain the audio ring every blank, including during the kernel and asset loads.
start :: proc(system: ^machine.Machine) -> bool {
	scratch: [machine.SAMPLE_CAPACITY * 2]i16
	for _ in 0 ..< 900 {
		if !advance(system, scratch[:]) {
			return false
		}
		if playing(system) {
			return true
		}
	}
	return false
}

write_frame :: proc(system: ^machine.Machine, rgb: []byte) -> bool {
	if !machine.frame_rgb(system, rgb) {
		return false
	}
	for sent := 0; sent < len(rgb); {
		n, err := os.write(os.stdout, rgb[sent:])
		if err != nil || n <= 0 {
			return false
		}
		sent += n
	}
	return true
}

measure :: proc(system: ^machine.Machine, pcm: []i16, movie: bool) -> bool {
	cuts := [?]int{16, 36, 56, 76, 96, 120, 144, 164, 180}
	rgb := make([]byte, machine.RGB_BYTES)
	defer delete(rgb)
	initial := peek(system, machine.VIDEO_GFX_PUBLISHED_OFFSET)
	last := initial
	previous, gaps := initial, 0
	section, begin := 0, 0
	peak: u32
	for i in 0 ..< REFRESHES {
		first := i * AUDIO_PER_BLANK * 2
		if !advance(system, pcm[first:first + AUDIO_PER_BLANK * 2]) {
			return false
		}
		position, ok := machine.sound_peek(system, machine.SOUND_CHANNEL_BASE + 0x20)
		if !ok || abs(int(position) - ((i + 1) * 11025 / 60)) > 185 {
			fmt.eprintfln("Sound cursor out of sync at %d: %d", i, position)
			return false
		}
		published := peek(system, machine.VIDEO_GFX_PUBLISHED_OFFSET)
		if published != previous + 1 {
			gaps += 1
		}
		previous = published
		if movie && i % 2 == 0 && !write_frame(system, rgb) {
			return false
		}
		if i >= 3 {
			peak = max(peak, peek(system, machine.VIDEO_GFX_FRAME_COST_OFFSET))
		}
		if i + 1 == cuts[section] * 60 {
			now := peek(system, machine.VIDEO_GFX_PUBLISHED_OFFSET)
			fmt.eprintfln("%d s: %d publications in %d refreshes, peak sampled cost %d",
			              cuts[section], now - last, i + 1 - begin, peak)
			if now == last {
				return false
			}
			last, begin, peak = now, i + 1, 0
			section += 1
		}
	}
	fmt.eprintfln("AFTERGLOW: %d publications in %d refreshes", last - initial, REFRESHES)
	fmt.eprintfln("Refreshes without exactly one new picture: %d", gaps)
	return gaps == 0 && peek(system, machine.VIDEO_GFX_COMMIT_REFUSALS_OFFSET) == 0 &&
	       peek(system, machine.VIDEO_GFX_UPLOAD_REFUSALS_OFFSET) == 0
}

main :: proc() {
	if len(os.args) != 3 && len(os.args) != 4 {
		fmt.eprintln("Usage: afterglow KERNEL DISK [STEREO.pcm] (optional RGB24 to stdout)")
		os.exit(2)
	}
	image, err := os.read_entire_file(os.args[1], context.allocator)
	if err != nil {
		os.exit(1)
	}
	defer delete(image)
	system: machine.Machine
	if !machine.init(&system, config = machine.EMULATOR_2_MIN_CONFIG) {
		os.exit(1)
	}
	defer machine.destroy(&system)
	if !machine.load_disk_file(&system, os.args[2]) || !machine.load_native(&system, image) ||
	   !start(&system) {
		fmt.eprintln("Could not start AFTERGLOW")
		os.exit(1)
	}
	movie := len(os.args) == 4
	pcm := make([]i16, REFRESHES * AUDIO_PER_BLANK * 2)
	defer delete(pcm)
	if !measure(&system, pcm, movie) {
		fmt.eprintln("AFTERGLOW playback check failed")
		os.exit(1)
	}
	if movie && os.write_entire_file(os.args[3], slice.to_bytes(pcm)) != nil {
		os.exit(1)
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
