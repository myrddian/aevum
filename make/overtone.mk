# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

OVER = examples/sound/overtone
OVER_LIBS = build/libgfxcore.o build/libdraw.o build/libg2-driver.o build/libsnd.o
OVER_SRC = $(OVER)/main.c $(OVER)/music.c $(OVER)/panel.c

build/overtone: $(OVER_SRC) $(OVER)/overtone.h $(OVER_LIBS) $(COMPILER_RUNTIME) $(KERNEL_HEADERS) \
                build/aevumcc build/aevum-ld build/libc.o make/overtone.mk
	build/aevumcc --compile-all --isa=7 -c -I kernel/include -I $(OVER) -o $@.o $(OVER_SRC)
	build/aevum-ld --libc build/libc.o -o $@ $@.o $(OVER_LIBS)

build/OVER.DSP: $(OVER)/patch.py $(OVER)/voice.asm build/aevum-dsp
	python3 -B $< > build/overtone.asm
	build/aevum-dsp asm build/overtone.asm -o $@
	build/aevum-dsp check $@

build/PANEL.DAT: $(OVER)/panel.py build/font8x16.bin
	python3 -B $< $@ build/font8x16.bin

build/overtone-demo.img: build/overtone.img
	cp $< $@.tmp
	printf 'SESSION=/DEMO/OVERTONE\n' > $@.cfg
	build/aevum-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	mv $@.tmp $@

.PHONY: demo-overtone test-overtone
demo-overtone: build/overtone-demo.img build/kernel.c32n build/aevum-desktop
	build/aevum-desktop --graphics v2 --disk build/overtone-demo.img --disk-volatile build/kernel.c32n

test-overtone: build/shell.img build/overtone-demo.img build/kernel.c32n build/aevum-mcp
	PYTHONPATH=tests/integration python3 -B tests/benchmarks/overtone/run.py
