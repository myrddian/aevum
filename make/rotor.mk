# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

ROTOR = examples/sound/rotor
ROTOR_SRC = $(ROTOR)/main.c $(ROTOR)/score.c $(ROTOR)/themes.c $(ROTOR)/synth.c $(ROTOR)/pcm.c \
            $(ROTOR)/flight.c $(ROTOR)/ports.c

build/rotor: $(ROTOR_SRC) $(ROTOR)/rotor.h $(ROTOR)/patch.h $(ROTOR)/themes.h build/libsnd.o $(COMPILER_RUNTIME) $(KERNEL_HEADERS) \
             build/aevumcc build/aevum-ld build/libc.o make/rotor.mk
	build/aevumcc --compile-all --isa=7 -c -I kernel/include -I $(ROTOR) -o $@.o $(ROTOR_SRC)
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libsnd.o

build/ROTOR.PCM: $(ROTOR)/samples.py
	python3 -B $< $@

build/ROTOR.DSP: $(ROTOR)/patch.py $(ROTOR)/patch.h $(ROTOR)/voice.asm build/aevum-dsp
	python3 -B $< > build/rotor.asm
	build/aevum-dsp asm build/rotor.asm -o $@
	build/aevum-dsp check $@

build/rotor-demo.img: build/shell.img build/aevum-disk
	cp $< $@.tmp
	printf 'SESSION=/DEMO/ROTOR\n' > $@.cfg
	build/aevum-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	mv $@.tmp $@

.PHONY: demo-rotor
demo-rotor: build/rotor-demo.img build/kernel.c32n build/aevum-desktop
	build/aevum-desktop --graphics v2 --disk $< --disk-volatile build/kernel.c32n
