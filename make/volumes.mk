# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

DISK_LOADER = $(BOOT_SOURCES) boot/disk.c kernel/geometry.c kernel/entry.c

build/disk-loader.c32n: boot/disk_stage.c $(DISK_LOADER) $(KERNEL_HEADERS) build/cons32cc $(COMPILER_RUNTIME) make/volumes.mk
	$(BOOT_CC) -o $@ boot/disk_stage.c $(filter-out boot/stage.c,$(DISK_LOADER))
	printf '%s' 'CONS32:MMU:USER1' >>$@

build/boot0.vhd: build/kernel.o build/cons32-disk make/volumes.mk
	build/cons32-disk $@.tmp format
	build/cons32-disk $@.tmp put build/kernel.o /KERNEL
	mv $@.tmp $@

build/system0.vhd: build/default.img
	cp $< $@.tmp
	mv $@.tmp $@

build/user0.vhd: build/cons32-disk
	build/cons32-disk $@.tmp format
	mv $@.tmp $@

build/boot0.rom: build/disk-loader.c32n
	cp $< $@

build/boot1.rom: build/native-stack-v6-mmu.c32u
	cp $< $@

.PHONY: split-images
split-images: build/boot0.rom build/boot1.rom build/boot0.vhd build/system0.vhd build/user0.vhd

.PHONY: test-volumes
test: test-volumes
test-volumes: build/cons32-mcp build/disk-loader.c32n build/cons32-disk build/shell.img \
              build/boot0.vhd build/user0.vhd build/kernel.o
	sh tests/integration/kernel/volumes.sh $^

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
