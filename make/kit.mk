# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# LIBKIT: the GUI object toolkit. Its probe draws on an in-memory canvas with no desktop, then runs
# again as a desktop client for the theme-changed event.

LIBKIT_NAMES = kit_register kit_create kit_destroy kit_measure kit_place kit_draw kit_event kit_get kit_set \
               kit_notify kit_fill kit_bevel kit_text kit_icon kit_decode kit_theme_load

LIBKIT_HEADERS = system/libkit/kit.h system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME)

build/libkit-canvas.o: system/libkit/canvas.c $(LIBKIT_HEADERS) system/include/software_font.h build/font8x16.h build/cons32cc
	build/cons32cc --isa=7 -I kernel/include -I system/libgui -o $@ $<

build/libkit-%.o: system/libkit/%.c $(LIBKIT_HEADERS) build/cons32cc
	build/cons32cc --isa=7 -I kernel/include -I system/libgui -o $@ $<

build/libkit.o: build/libkit-object.o build/libkit-canvas.o build/libkit-event.o build/libkit-theme.o build/cons32-ld
	build/cons32-ld --library $(addprefix --export ,$(LIBKIT_NAMES)) -o $@ $(filter %.o,$^)

build/kit-probe: tests/integration/gui/kit_probe.c $(LIBKIT_HEADERS) build/libkit.o build/libgui.o build/libc.o \
                 build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -I system/libkit -o $@.o $<
	build/cons32-ld --libc build/libc.o -o $@ $@.o build/libkit.o build/libgui.o

.PHONY: test-libkit
test-libkit: build/kit-probe build/cons32-mcp build/kernel.c32n build/cons32-disk build/shell.img build/gui-v2.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/kit.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
