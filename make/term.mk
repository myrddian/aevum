# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# TERM, the LIBKIT terminal (system/term, docs/superpowers/specs/2026-12-19-terminal-app-design.md): it owns
# a console, runs a program on it and draws its cells as draw lists. It is /BIN/TERM on system-v2.img.

TERM_PARTS = term view history select ink keys wait
TERM_OBJS = $(foreach part,$(TERM_PARTS),build/term-$(part).o)

build/term-%.o: system/term/%.c system/term/term.h $(LIBKIT_HEADERS) build/cons32cc
	build/cons32cc --isa=7 -I kernel/include -I system/libkit -o $@ $<

build/programs/TERM: $(TERM_OBJS) build/libkit.o build/libgui.o build/libc.o build/cons32-ld
	mkdir -p $(@D)
	build/cons32-ld --libc build/libc.o -o $@ $(TERM_OBJS) build/libkit.o build/libgui.o

# TERM's colour probe (tests/integration/gui/term.py term_colours): 18 attribute pairs on one row.
build/term-colours: tests/integration/gui/term_colours.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/libc.o \
                    build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -o $@.o tests/integration/gui/term_colours.c
	build/cons32-ld --libc build/libc.o -o $@ $@.o

# TERM's history probe (term.py term_history, term_flood_history): numbered lines, more on f.
build/term-lines: tests/integration/gui/term_lines.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/libc.o \
                  build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -o $@.o tests/integration/gui/term_lines.c
	build/cons32-ld --libc build/libc.o -o $@ $@.o

# TERM's input probe (term.py term_copy_paste, term_ctrl_c_passes, term_exit): reports each key and
# character, prints the clipboard on p and ends with exit code 3 on q.
build/term-input: tests/integration/gui/term_input.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/libgui.o build/libc.o \
                 build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -I system/libgui -o $@.o tests/integration/gui/term_input.c
	build/cons32-ld --libc build/libc.o -o $@ $@.o build/libgui.o

# TERM's no-spin probe (term_wait.py term_no_spin): rewrites one cell until q.
build/term-same: tests/integration/gui/term_same.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/libc.o \
                 build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -o $@.o tests/integration/gui/term_same.c
	build/cons32-ld --libc build/libc.o -o $@ $@.o

# A /BIN/TERM that ends at once (term_boot.py term_lost_shell).
build/term-quits: tests/integration/gui/term_quits.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/libc.o \
                  build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -o $@.o tests/integration/gui/term_quits.c
	build/cons32-ld --libc build/libc.o -o $@ $@.o

# A /BIN/TERM that opens no window for 9 s, then ends (term_boot.py term_slow_tile).
build/term-slow: tests/integration/gui/term_slow.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/libc.o \
                 build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -o $@.o tests/integration/gui/term_slow.c
	build/cons32-ld --libc build/libc.o -o $@ $@.o

# Windows closed in the desktop turn of their first draw list (term_boot.py term_flash_textures).
build/term-flash: tests/integration/gui/term_flash.c system/drawlist/drawlist.h system/libgui/protocol.h \
                  build/drawlist.o build/libgui.o build/libc.o build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -I system/libgui -I system/drawlist -o $@.o tests/integration/gui/term_flash.c
	build/cons32-ld --libc build/libc.o -o $@ $@.o build/drawlist.o build/libgui.o

.PHONY: test-term
test: test-term
test-term: build/kernel-supervisor.c32n build/term-same build/term-colours build/term-lines build/term-input build/term-quits build/term-slow build/term-flash \
           build/cons32-mcp build/kernel.c32n build/cons32-disk build/gui-v2.img build/desktop-v2.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/term.py
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/term_boot.py
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/term_wait.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
