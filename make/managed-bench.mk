# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

SCENE2_SOURCES = $(SCENE_BENCH)/fixture.c $(SCENE_BENCH)/managed/main.c
SCENE2_LIBS = build/libscene2.o build/libgfxcore.o build/compat/libg2-driver.o

build/scene2-bench.o: $(SCENE2_SOURCES) $(SCENE_BENCH)/bench.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/cons32cc
	build/cons32cc --compile-all --isa=7 -c -I kernel/include -o $@ $(SCENE2_SOURCES)

build/scene2-bench: build/scene2-bench.o $(SCENE2_LIBS) build/libc.o build/cons32-ld
	build/cons32-ld --libc build/libc.o -o $@ $< $(SCENE2_LIBS)

.PHONY: test-scene2 bench-scene2 profile-scene2
test-scene2 bench-scene2 profile-scene2: build/scene2-bench build/scene-bench build/system-v2.img \
                                         build/kernel.c32n build/cons32-mcp build/cons32-disk
test-scene2 bench-scene2:
	PYTHONPATH=tests/integration python3 -B $(SCENE_BENCH)/run.py $@

profile-scene2: build/ld-symbols
	PYTHONPATH=tests/integration python3 -B $(SCENE_BENCH)/phases.py

.PHONY: bench-scene2-pp
bench-scene2-pp: build/scene2-bench build/system-v2.img build/kernel.c32n build/cons32-monitor build/cons32-disk
	python3 -B $(SCENE_BENCH)/pp.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
