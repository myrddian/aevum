# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# See LICENSE for the terms governing use, modification, and redistribution.

MATH_SOURCES = system/libmath/tables.c system/libmath/lighting.c
MATH_EXPORTS = math_load math_generate math_build math_compose math_quantize math_blend4 math_diffuse math_q15_mac

build/math_tables.h: system/libmath/generate.py compiler/runtime/include/cons32_math.h | build
	python3 -B $^ $@.tmp
	mv $@.tmp $@

build/libmath.o: $(MATH_SOURCES) build/math_tables.h $(COMPILER_RUNTIME) build/cons32cc build/cons32-ld make/libmath.mk
	build/cons32cc --compile-all --isa=7 -c -I build -o build/libmath-tables.o $(MATH_SOURCES)
	build/cons32-ld --library $(addprefix --export ,$(MATH_EXPORTS)) -o $@ build/libmath-tables.o

build/math-cpu: tests/libmath/cpu.c build/libmath.o build/libc.o build/cons32cc build/cons32-ld $(COMPILER_RUNTIME)
	build/cons32cc --isa=7 -o $@.o $<
	build/cons32-ld --libc build/libc.o -o $@ $@.o build/libmath.o

MATH_PP_LIBS = build/libmath.o build/libpp.o build/libgfxcore.o build/libg2-driver.o
build/math-pp: tests/libmath/pp.c $(MATH_PP_LIBS) build/libc.o build/cons32cc build/cons32-ld \
               $(COMPILER_RUNTIME) $(KERNEL_HEADERS)
	$(LIBGFX_CC) -o $@.o $<
	build/cons32-ld --libc build/libc.o -o $@ $@.o $(MATH_PP_LIBS)

build/LUTLIGHT.DAT: examples/graphics/lutlight/shape.py | build
	python3 -B $< $@

build/lutlight: examples/graphics/lutlight/main.c $(MATH_PP_LIBS) build/libc.o build/cons32cc build/cons32-ld \
                $(COMPILER_RUNTIME) $(KERNEL_HEADERS)
	$(LIBGFX_CC) -o $@.o $<
	build/cons32-ld --libc build/libc.o -o $@ $@.o $(MATH_PP_LIBS)

.PHONY: test-libmath
test: test-libmath
test-libmath: build/math-cpu build/math-pp build/shell.img build/kernel.c32n build/cons32-mcp build/cons32-disk
	PYTHONPATH=tests/integration python3 -B tests/libmath/run.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
