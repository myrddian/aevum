# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


LOGO_SOURCES = $(wildcard system/logo/*.c)
LOGO_HEADERS = $(wildcard system/logo/*.h) system/gui/paint.HC system/libgui/protocol.h

build/system-objs/LOGO.o: $(SOFTWARE_FONT)
build/system-objs/LOGO.o: build/logo-art.h $(LOGO_SOURCES) $(LOGO_HEADERS) $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	mkdir -p $(@D)
	build/aevumcc --compile-all --isa=7 -c -I kernel/include -I build -o $@ $(LOGO_SOURCES)

build/programs/LOGO: build/system-objs/LOGO.o build/libgui.o build/compat/libgfx.o build/libsnd.o build/libc.o build/aevum-ld
	mkdir -p $(@D)
	build/aevum-ld --libc build/libc.o -o $@ $< build/libgui.o build/compat/libgfx.o build/libsnd.o

.PHONY: run-logo run-logo-v2 run-logo-gui run-logo-gui-v2 test-logo

run-logo run-logo-gui: build/aevum-desktop build/kernel.c32n build/system-v1.img
	sh tools/logo-session.sh v1 $(if $(findstring gui,$@),gui,studio)

run-logo-v2 run-logo-gui-v2: build/aevum-desktop build/kernel.c32n build/system-v2.img
	sh tools/logo-session.sh v2 $(if $(findstring gui,$@),gui,studio)

LOGO_LANGUAGE = $(addprefix system/logo/,arithmetic.c control.c engine.c io.c lessons.c lists.c numbers.c \
                reader.c targets.c turtle.c values.c watch.c words.c)

build/logo-art.h: build/logo-book
	$< > $@.tmp
	mv $@.tmp $@

build/logo-book: tools/logo-book.c $(LOGO_LANGUAGE) $(LOGO_HEADERS) | build
	$(CC) $(CFLAGS) $(C99_FLAGS) -Isystem/logo $< $(LOGO_LANGUAGE) -o $@

build/logo-language: tests/logo/language.c $(LOGO_LANGUAGE) $(LOGO_HEADERS) | build
	$(CC) $(CFLAGS) $(C99_FLAGS) -Isystem/logo $< $(LOGO_LANGUAGE) -o $@

build/logo-controls: tests/logo/controls.c system/logo/controls.c system/logo/controls.h | build
	$(CC) $(CFLAGS) $(C99_FLAGS) -Isystem/logo $< system/logo/controls.c -o $@

build/logo-manual: tests/logo/manual.c system/logo/manual.c system/logo/manual.h $(LOGO_LANGUAGE) $(LOGO_HEADERS) | build
	$(CC) $(CFLAGS) $(C99_FLAGS) -Isystem/logo $< system/logo/manual.c $(LOGO_LANGUAGE) -o $@

.PHONY: test-logo-workspace
test-logo-workspace: build/aevum-mcp build/kernel.c32n build/system-v1.img build/system-v2.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/logo_workspace.py

.PHONY: test-logo-debug
test-logo-debug: build/aevum-mcp build/kernel.c32n build/system-v1.img build/system-v2.img build/gui-v1.img build/gui-v2.img build/default.img build/shell.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/logo_debug.py

# Each of these boots Logo many times at once. Apart, each stays under 60 seconds.
LOGO_KEY_TESTS = test-logo-keys test-logo-walk test-logo-outline test-logo-safe test-logo-typing \
                 test-logo-manual test-logo-tries test-logo-leave test-logo-help test-logo-journey
.PHONY: $(LOGO_KEY_TESTS)
$(LOGO_KEY_TESTS): test-logo-%: build/aevum-mcp build/aevum-disk build/kernel.c32n build/system-v1.img build/system-v2.img build/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/logo_$*.py

test-logo: test-logo-workspace test-logo-debug $(LOGO_KEY_TESTS) build/logo-language build/logo-controls build/logo-manual
	build/logo-controls
	build/logo-language
	build/logo-manual
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/logo.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
