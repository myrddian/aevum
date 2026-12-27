# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

include toolchain/dsp/tools.mk
include tests/dsp/emulator/emulator.mk

LIBSND_EXPORTS += snd_dsp_validate snd_dsp_info snd_dsp_load snd_dsp_play snd_dsp_apply \
                  snd_dsp_stop snd_dsp_drop

build/TONE.DSP: toolchain/dsp/examples/tone.asm build/aevum-dsp
	build/aevum-dsp asm $< -o $@

build/ECHO.DSP: toolchain/dsp/examples/echo.asm build/aevum-dsp
	build/aevum-dsp asm $< -o $@

build/system-objs/DSP.o: system/sound/dsp.HC $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	mkdir -p $(@D)
	build/aevumcc -I kernel/include -o $@ $<

build/programs/DSP: build/system-objs/DSP.o build/libc.o build/libsnd.o build/aevum-ld
	mkdir -p $(@D)
	build/aevum-ld --libc build/libc.o -o $@ $< build/libsnd.o

build/system-v1.img: build/programs/DSP build/TONE.DSP build/ECHO.DSP make/dsp.mk

build/dsp-client: tests/dsp/client.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc \
                  build/libsnd.o build/libc.o build/aevum-ld
	build/aevumcc -c -I kernel/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libsnd.o

.PHONY: test-dsp-stack
test-dsp-stack: build/dsp-client build/shell.img build/kernel.c32n build/aevum-mcp
	sh tests/dsp/session.sh

test-suites: test-dsp-tools test-synth-emulator test-dsp-stack
