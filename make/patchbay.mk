# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

BAY = examples/sound/patchbay
BAY_LIBS = build/libpp.o build/libgfxcore.o build/libdraw.o build/libg2-driver.o build/libsnd.o
BAY_SRC = $(BAY)/main.c $(BAY)/compile.c $(BAY)/shape.c $(BAY)/music.c $(BAY)/panel.c

build/patchbay: $(BAY_SRC) $(BAY)/bay.h $(BAY_LIBS) $(COMPILER_RUNTIME) $(KERNEL_HEADERS) \
                build/cons32cc build/cons32-ld build/libc.o make/patchbay.mk
	build/cons32cc --compile-all --isa=7 -c -I kernel/include -I $(BAY) -o $@.o $(BAY_SRC)
	build/cons32-ld --libc build/libc.o -o $@ $@.o $(BAY_LIBS)

build/BAY.DAT: $(BAY)/panel.py build/font8x16.bin
	python3 -B $< $@ build/font8x16.bin

build/patchbay-demo.img: build/patchbay.img build/cons32-disk
	cp $< $@.tmp
	printf 'SESSION=/DEMO/PATCHBAY\n' > $@.cfg
	build/cons32-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	mv $@.tmp $@

.PHONY: demo-patchbay test-patchbay
demo-patchbay: build/patchbay-demo.img build/kernel.c32n build/cons32-desktop
	build/cons32-desktop --graphics v2 --disk $< --disk-volatile build/kernel.c32n

test-patchbay: build/shell.img build/patchbay-demo.img build/kernel.c32n build/cons32-mcp
	PYTHONPATH=tests/integration python3 -B tests/benchmarks/patchbay/run.py
