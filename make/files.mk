# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# FILES, the file explorer (system/files), a LIBKIT program. It is /BIN/FILES on system-v2.img, so on
# every image with the V2 desktop.

FILES_OBJS = $(patsubst system/files/%.c,build/files-%.o,$(sort $(wildcard system/files/*.c)))

$(FILES_OBJS): build/files-%.o: system/files/%.c system/files/files.h system/files/model.h \
               system/gui/desktop_protocol.h $(LIBKIT_HEADERS) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -o $@ $<

build/programs/FILES: $(FILES_OBJS) build/libkit.o build/libgui.o build/libobj.o build/libc.o build/aevum-ld
	mkdir -p $(@D)
	build/aevum-ld --libc build/libc.o -o $@ $(FILES_OBJS) build/libkit.o build/libgui.o build/libobj.o

# The file explorer on the V2 desktop, each check on a disk of its own.
FILES_TESTS = $(addprefix test-gui-v2-files-,browse keys typed sorting outside many opening properties full_desktop \
                commands themes)
FILES_CHANGE_TESTS = $(addprefix test-gui-v2-files-change-,folders renaming copying moving protected full other_disk stopping)
FILES_BIN_TESTS = $(addprefix test-gui-v2-files-bin-,trashing emptying fast user dragging crafted)
FILES_ALL_TESTS = $(FILES_TESTS) $(FILES_CHANGE_TESTS) $(FILES_BIN_TESTS)
.PHONY: test-gui-v2-files $(FILES_ALL_TESTS)
test-gui-v2: test-gui-v2-files
test-gui-v2-files: $(FILES_ALL_TESTS)
$(FILES_ALL_TESTS): build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img build/font8x16.bin \
                    build/font8x16_smooth.bin
$(FILES_TESTS): test-gui-v2-files-%:
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/files.py $*
$(FILES_CHANGE_TESTS): test-gui-v2-files-change-%:
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/files_change.py $*
$(FILES_BIN_TESTS): test-gui-v2-files-bin-%:
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/files_bin.py $*

# The time the window takes: a measurement, in no test target.
.PHONY: bench-files
bench-files: build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img build/font8x16.bin \
             build/font8x16_smooth.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/files_bench.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
