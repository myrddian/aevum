# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

GLOW = examples/graphics/afterglow
GLOW_LIBS = build/libpp.o build/libgfxcore.o build/libg2-driver.o build/libsnd.o
GLOW_SOURCES = $(GLOW)/show.c $(GLOW)/effects.c $(GLOW)/crystal.c

build/glow-bin: $(GLOW_SOURCES) $(GLOW)/glow.h $(GLOW_LIBS) $(COMPILER_RUNTIME) $(KERNEL_HEADERS) \
                build/cons32cc build/cons32-ld build/libc.o
	build/cons32cc --compile-all --isa=6 -c -I kernel/include -I $(GLOW) -o $@.o $(GLOW_SOURCES)
	build/cons32-ld --libc build/libc.o -o $@ $@.o $(GLOW_LIBS)

build/GLOW.DAT: $(GLOW)/art.py | build
	python3 -B $< $@

build/GLOW.PCM: $(GLOW)/score.py | build
	python3 -B $< $@

build/afterglow.img: build/system-v2.img build/glow-bin build/GLOW.DAT build/GLOW.PCM build/cons32-disk
	cp $< $@.tmp
	build/cons32-disk $@.tmp put build/glow-bin /DEMO/AFTERGLOW
	build/cons32-disk $@.tmp put build/GLOW.DAT /DEMO/GLOW.DAT
	build/cons32-disk $@.tmp put build/GLOW.PCM /DEMO/GLOW.PCM
	mv $@.tmp $@

build/afterglow-demo.img: build/afterglow.img
	cp $< $@.tmp
	printf 'SESSION=/DEMO/AFTERGLOW\n' > $@.cfg
	build/cons32-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	mv $@.tmp $@

.PHONY: demo-afterglow
demo-afterglow: build/afterglow-demo.img build/cons32-desktop build/kernel.c32n
	build/cons32-desktop --graphics v2 --disk $< --disk-volatile build/kernel.c32n

build/glow-capture: tests/benchmarks/afterglow/main.odin $(MACHINE_SOURCES) build/libcons32.a
	$(ODIN) build tests/benchmarks/afterglow $(ODIN_FLAGS) $(ODIN_STYLE) -vet -o:speed -out:$@

.PHONY: bench-afterglow
bench-afterglow: build/glow-capture build/afterglow-demo.img build/kernel.c32n
	build/glow-capture build/kernel.c32n build/afterglow-demo.img

.PHONY: test-afterglow
test-afterglow: build/cons32-mcp build/afterglow.img build/kernel.c32n
	PYTHONPATH=tests/integration python3 -B tests/benchmarks/afterglow/controls.py --graphics v2

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
