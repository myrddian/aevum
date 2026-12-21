/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package desktop

import "core:strings"
import "core:testing"
import cpu "cons32:simulator/bindings"
import "cons32:simulator/machine"

@(test)
desktop_options :: proc(t: ^testing.T) {
	defer free_all(context.temp_allocator)
	plain, plain_ok := parse_options({"--once", "p.c32n"})
	testing.expect(t, plain_ok)
	testing.expect_value(t, plain.config, machine.V2_CONFIG)
	testing.expect_value(t, plain.ram_bytes, machine.V2_RAM_BYTES)

	legacy, legacy_ok := parse_options({"--graphics", "emulator_1", "--once", "p.c32n"})
	testing.expect(t, legacy_ok)
	testing.expect_value(t, legacy.config, machine.EMULATOR_1_CONFIG)

	testing.expect(t, !plain.fast_boot)
	quick, quick_ok := parse_options({"--fast-boot", "p.c32n"})
	testing.expect(t, quick_ok && quick.fast_boot)
	_, duplicate := parse_options({"--fast-boot", "--fast-boot", "p.c32n"})
	testing.expect(t, !duplicate)

	v2, v2_ok := parse_options({"--graphics", "v2", "--once", "p.c32n"})
	testing.expect(t, v2_ok)
	testing.expect_value(t, v2.config, machine.V2_CONFIG)
	testing.expect_value(t, v2.config.graphics, cpu.GRAPHICS_COMPACT)

	sized, sized_ok := parse_options({"--graphics", "emulator_2", "--vram-mib", "32", "--once", "p.c32n"})
	testing.expect(t, sized_ok)
	testing.expect_value(t, sized.config.vram, u32(32 * 1_048_576))

	refused, refused_ok := parse_options({"--tram-map-kib", "64", "--once", "p.c32n"})
	testing.expect(t, !refused_ok)
	testing.expect(t, strings.contains(refused.message, "--tram-map-kib needs --graphics emulator_2"))

	_, bad_ok := parse_options({"--graphics", "v3", "--once", "p.c32n"})
	testing.expect(t, !bad_ok)
	_, missing_ok := parse_options({"--once", "p.c32n", "--graphics"})
	testing.expect(t, !missing_ok)
}

@(test)
fast_boot_stops_at_first_audible_frame :: proc(t: ^testing.T) {
	audio := Audio_Output{fast_boot = true}
	testing.expect(t, skip_boot_silence(&audio, []i16{0, 0}))
	testing.expect(t, !skip_boot_silence(&audio, []i16{0, 0, 0, -1}))
	testing.expect(t, !skip_boot_silence(&audio, []i16{0, 0}))
}
