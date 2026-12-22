# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

DSP_TOOL_SOURCES := $(wildcard toolchain/dsp/*.c)

build/aevum-dsp: $(DSP_TOOL_SOURCES) toolchain/dsp/dsp.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(C17_FLAGS) $(DSP_TOOL_SOURCES) -o $@

.PHONY: test-dsp-tools
test-dsp-tools: build/aevum-dsp
	python3 -B tests/dsp/tools/check.py $<
