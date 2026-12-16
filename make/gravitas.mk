# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

GRAV = examples/graphics/gravitas
GRAV_LIBS = build/libpp.o build/libgfxcore.o build/libdraw.o build/libg2-driver.o build/libsnd.o
GRAV_SRC = $(GRAV)/main.c $(GRAV)/gravity.c $(GRAV)/sky.c $(GRAV)/sound.c \
           $(GRAV)/kernels.c $(GRAV)/reference.c $(GRAV)/lights.c

build/gravitas: $(GRAV_SRC) $(GRAV)/gravitas.h $(GRAV_LIBS) $(COMPILER_RUNTIME) $(KERNEL_HEADERS) \
                build/cons32cc build/cons32-ld build/libc.o make/gravitas.mk
	build/cons32cc --compile-all --isa=7 -c -I kernel/include -I $(GRAV) -o $@.o $(GRAV_SRC)
	build/cons32-ld --libc build/libc.o -o $@ $@.o $(GRAV_LIBS)

build/GRAV.DAT: $(GRAV)/atlas.py build/font8x16.bin
	python3 -B $< $@ build/font8x16.bin

build/gravitas.img: build/ppcheck.img build/gravitas build/GRAV.DAT build/cons32-disk
	cp $< $@.tmp
	build/cons32-disk $@.tmp put build/gravitas /DEMO/GRAVITAS
	build/cons32-disk $@.tmp put build/GRAV.DAT /DEMO/GRAV.DAT
	mv $@.tmp $@

.PHONY: test-gravitas demo-gravitas
test-gravitas: build/gravitas-demo.img build/kernel.c32n build/cons32-mcp
	PYTHONPATH=tests/integration python3 -B tests/benchmarks/gravitas/run.py

build/gravitas-demo.img: build/gravitas.img
	cp $< $@.tmp
	printf 'SESSION=/DEMO/GRAVITAS\n' > $@.cfg
	build/cons32-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	mv $@.tmp $@

demo-gravitas: build/gravitas-demo.img build/kernel.c32n build/cons32-desktop
	build/cons32-desktop --graphics v2 --disk build/gravitas-demo.img --disk-volatile build/kernel.c32n
