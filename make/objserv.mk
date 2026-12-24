# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# The object server, /BIN/OBJSERV, which /SYS/BOOT.CFG names with SERVICE=, and LIBOBJ, its client
# library. Both are on every system image.

LIBOBJ_NAMES = obj_class_list obj_class_find obj_class_rescan
LIBOBJ_HEADERS = system/libobj/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME)
OBJSERV_SOURCES = $(wildcard system/objserv/*.HC) $(LIBOBJ_HEADERS)

# The registry's files, which the system image puts in /SYS/CLASSES (Makefile).
CLASS_FILES = $(sort $(wildcard system/classes/*.CLS))

build/libobj-client.o: system/libobj/libobj.c $(LIBOBJ_HEADERS) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libobj.o: build/libobj-client.o build/aevum-ld
	build/aevum-ld --library $(addprefix --export ,$(LIBOBJ_NAMES)) -o $@ $<

build/programs/OBJSERV: system/objserv/objserv.HC $(OBJSERV_SOURCES) build/libc.o build/aevumcc build/aevum-ld
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -o build/objserv.o $<
	build/aevum-ld --libc build/libc.o -o $@ build/objserv.o

build/system-v1.img: build/programs/OBJSERV build/libobj.o $(CLASS_FILES) make/objserv.mk

build/class-probe: $(wildcard tests/integration/objserv/*.c tests/integration/objserv/*.h) $(LIBOBJ_HEADERS) \
                   system/libgui/protocol.h system/gui/desktop_protocol.h build/libobj.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libobj -o $@.o tests/integration/objserv/class_probe.c
	build/aevumcc --isa=7 -I kernel/include -I system/libobj -o $@-server.o tests/integration/objserv/server_verbs.c
	build/aevumcc --isa=7 -I kernel/include -I system/libobj -o $@-gui.o tests/integration/objserv/gui_verbs.c
	build/aevumcc --isa=7 -I kernel/include -I system/libobj -o $@-handles.o tests/integration/objserv/handle_verbs.c
	build/aevum-ld --libc build/libc.o -o $@ $@.o $@-server.o $@-gui.o $@-handles.o build/libobj.o

# ClassParse, the object server's class file parser, runs on the host, over the system's files too.
.PHONY: test-class-file
test-suites: test-class-file
test-class-file: build/class-file-test $(CLASS_FILES)
	build/class-file-test $(CLASS_FILES)

build/class-file-test: tests/integration/objserv/class_file_test.c system/objserv/class_file.HC \
                       compiler/runtime/include/aevum_object.h
	mkdir -p $(@D)
	$(CC) $(C17_FLAGS) -idirafter compiler/runtime/include -o $@ $<

# The object server beside the shell, through the class probe and /BIN/CLASSES.
.PHONY: test-objserv
test-suites: test-objserv
test-objserv: build/class-probe build/class-file-test build/aevum-mcp build/kernel.c32n build/aevum-disk \
              build/shell.img
	PYTHONPATH=tests/integration python3 -B tests/integration/objserv.py

# The desktop as a client of the object server.
.PHONY: test-gui-v2-classes
test-gui-v2-classes: build/class-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img \
                     build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/classes.py

# What the object server costs (tests/gui/class_bench.py): a measurement, in no test target. Half of it
# boots build/objserv-scan-bench, OBJSERV built to time its first scan, in place of /BIN/OBJSERV.
build/objserv-scan-bench: tests/gui/scan_bench.HC $(OBJSERV_SOURCES) build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o

.PHONY: bench-classes
bench-classes: build/class-probe build/objserv-scan-bench build/aevum-mcp build/kernel.c32n build/aevum-disk \
               build/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/class_bench.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
