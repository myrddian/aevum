# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# ABOUT, the desktop's About window (system/about), a LIBKIT program. It is /BIN/ABOUT on
# system-v2.img, so on every image with the V2 desktop.

ABOUT_OBJS = build/about-about.o build/about-figures.o build/about-heading.o

build/about-%.o: system/about/%.c system/about/about.h $(LIBKIT_HEADERS) $(SOFTWARE_FONT) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -o $@ $<

build/programs/ABOUT: $(ABOUT_OBJS) build/libkit.o build/libgui.o build/libc.o build/aevum-ld
	mkdir -p $(@D)
	build/aevum-ld --libc build/libc.o -o $@ $(ABOUT_OBJS) build/libkit.o build/libgui.o

# The About window on the V2 desktop, from the System corner and the Run box.
.PHONY: test-gui-v2-about
test-gui-v2: test-gui-v2-about
test-gui-v2-about: build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img build/font8x16.bin \
                   build/tst/args
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/about.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
