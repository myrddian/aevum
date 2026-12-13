# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

LIQUID = examples/graphics/liquid
LIQUID_LIBS = build/libpp.o build/libgfxcore.o build/libg2-driver.o

build/liquid-bin: $(LIQUID)/main.c $(LIQUID_LIBS) $(COMPILER_RUNTIME) $(KERNEL_HEADERS) \
                  build/cons32cc build/cons32-ld build/libc.o
	build/cons32cc --isa=6 -I kernel/include -o $@.o $<
	build/cons32-ld --libc build/libc.o -o $@ $@.o $(LIQUID_LIBS)

build/LIQUID.DAT: $(LIQUID)/art.py | build
	python3 -B $< $@

build/liquid.img: build/system-v2.img build/liquid-bin build/LIQUID.DAT build/cons32-disk
	cp $< $@.tmp
	build/cons32-disk $@.tmp put build/liquid-bin /DEMO/LIQUID
	build/cons32-disk $@.tmp put build/LIQUID.DAT /DEMO/LIQUID.DAT
	mv $@.tmp $@

build/liquid-demo.img: build/liquid.img
	cp $< $@.tmp
	printf 'SESSION=/DEMO/LIQUID\n' > $@.cfg
	build/cons32-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	mv $@.tmp $@

.PHONY: demo-liquid
demo-liquid: build/liquid-demo.img build/cons32-desktop build/kernel.c32n
	build/cons32-desktop --graphics v2 --disk $< --disk-volatile build/kernel.c32n

.PHONY: bench-liquid test-liquid
bench-liquid test-liquid: build/liquid.img build/cons32-mcp build/kernel.c32n
	PYTHONPATH=tests/integration python3 -B tests/benchmarks/liquid.py $@ --graphics v2

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
