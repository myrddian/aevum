# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

.PHONY: test-synth-emulator

build/synth-emulator-test: tests/dsp/emulator/playback.c tests/components/sound_test.h build/libcons32.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(C17_FLAGS) -Itests/components -Ihardware/devices $< build/libcons32.a -o $@

test-synth-emulator: build/synth-emulator-test
	build/synth-emulator-test
