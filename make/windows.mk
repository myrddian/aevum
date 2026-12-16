# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# Native x64 tools for scripts/build-windows.ps1. Keep the source lists and
# guest recipes in the main Makefile. Use response files for long invocations.
include Makefile

WIN_CFLAGS = /nologo /O2 /MP4 /std:c17 /MT /wd5105 /D_CRT_SECURE_NO_WARNINGS
WIN_ODIN = $(ODIN) build $< $(ODIN_FLAGS) $(ODIN_STYLE) -vet -out:$@
WIN_OBJECTS = build/hw/cpu-unit.obj $(patsubst build/devices/%.o,build/hw/%.obj,$(DEVICE_OBJECTS))

.PHONY: windows-host
windows-host: build/cons32cc.exe build/cons32-ld.exe build/cons32-lispcache.exe build/logo-book.exe \
              build/railball/skater-art.exe build/cons32-modgen.exe build/cons32-disk.exe \
              build/cons32-native.exe build/cons32-fontgen.exe build/cons32-microasm.exe

build/cons32-fontgen.exe: tools/fontgen $(wildcard tools/fontgen/*.odin)
	$(WIN_ODIN)

build/cons32-microasm.exe: toolchain/microassembler $(wildcard toolchain/microassembler/*.odin) $(MICROCODE_SOURCES)
	$(WIN_ODIN)

build/cons32-native.exe: toolchain/native $(wildcard toolchain/native/*.odin) $(NATIVE_SOURCES)
	$(WIN_ODIN)

build/cons32-disk.exe: toolchain/disk $(wildcard toolchain/disk/*.odin)
	$(WIN_ODIN)

build/cons32-modgen.exe: tools/modgen $(wildcard tools/modgen/*.odin)
	$(WIN_ODIN)

# Host tools have separate object directories because their source names overlap.
define windows_tool
	$(file >$@.rsp,$(1))
	mkdir -p $@-obj
	cl $(WIN_CFLAGS) $(2) /Fo$@-obj/ /Fe$@ @$@.rsp /link /STACK:16777216
endef

build/cons32cc.exe: $(SSA_MODE_STAMP) $(COMPILER_SOURCES) $(COMPILER_HEADERS)
	$(call windows_tool,$(COMPILER_SOURCES),/DCONS32CC_SSA_DEFAULT=$(CONS32CC_SSA))

build/cons32-ld.exe: $(LD_SOURCES) $(LD_HEADERS) compiler/sys_host.c
	$(call windows_tool,$(LD_SOURCES) compiler/sys_host.c,/Icompiler)

build/cons32-lispcache.exe: WIN_CFLAGS += /wd4311 /wd4312
build/cons32-lispcache.exe: $(LISP_HOST_SOURCES) $(LISP_HEADERS) tools/lispcache/cons32.h $(KERNEL_HEADERS)
	$(call windows_tool,$(LISP_HOST_SOURCES),/DLISP_HOST_COMPILER /Itools/lispcache /Isystem/lisp /Ikernel/include)

build/railball/skater-art.exe: $(RAILBALL_ART) $(wildcard $(RAILBALL_DIR)/*.h) | build/railball
	$(call windows_tool,$(RAILBALL_ART))

build/logo-book.exe: tools/logo-book.c $(LOGO_LANGUAGE) $(LOGO_HEADERS)
	$(call windows_tool,tools/logo-book.c $(LOGO_LANGUAGE),/Isystem/logo)

build/railball:
	mkdir -p $@

# The bindings use this archive name on every platform. List its members
# explicitly so a deleted device cannot leak back in through an old object.
WIN_CLANG = clang-cl /nologo /O2 /std:c17 /MT $(CPPFLAGS) /c /clang:-O3
WIN_DEVICES = cl $(WIN_CFLAGS) $(CPPFLAGS) /c
ifeq ($(WIN_AVX2),1)
ifneq ($(WIN_PROFILE),1)
$(error WIN_AVX2 requires WIN_PROFILE=1)
endif
WIN_CLANG += /arch:AVX2
WIN_DEVICES = $(WIN_CLANG)
endif
ifeq ($(WIN_PROFILE),1)
WIN_CPU = $(WIN_CLANG) build/cpu-unit.c
WIN_TRAIN = build/bench-soccer.img build/bench-panel.img
windows-desktop: build/kernel.c32n $(WIN_TRAIN)
endif

.PHONY: windows-desktop
windows-desktop: build/cpu-unit.c build/font8x16.h build/font8x16.bin build/native-stack-v6.c32u
	$(file >build/hw.rsp,$(wildcard hardware/devices/*.c))
	$(file >build/lib.rsp,$(WIN_OBJECTS))
	mkdir -p build/hw
	$(WIN_DEVICES) @build/hw.rsp /Fobuild/hw/
ifeq ($(WIN_PROFILE),1)
	mkdir -p build/pgo
	$(WIN_CPU) /clang:-fprofile-instr-generate /Fobuild/hw/cpu-unit.obj
	lib /nologo /OUT:build/pgo/libcons32.a @build/lib.rsp
	$(ODIN) build tools/emulatorbench $(ODIN_FLAGS) $(ODIN_STYLE) -vet -o:speed \
	    -define:CONS32_PGO_TRAIN=true -out:build/pgo/train.exe \
	    -extra-linker-flags:"/include:__llvm_profile_runtime clang_rt.profile-x86_64.lib"
	rm -f build/pgo/cpu.profraw
	CONS32_EMULATOR_MIN_MHZ=0 CONS32_EMULATOR_DEBUG= CONS32_BUS_IDLE_RUNS= CONS32_EMULATOR_GRAPHICS=emulator_2 \
	    LLVM_PROFILE_FILE=build/pgo/cpu.profraw build/pgo/train.exe build/kernel.c32n $(WIN_TRAIN)
	llvm-profdata merge -o build/pgo/cpu.profdata build/pgo/cpu.profraw
	$(WIN_CPU) /clang:-fprofile-instr-use=build/pgo/cpu.profdata \
	    /clang:-Werror=profile-instr-out-of-date /Fobuild/hw/cpu-unit.obj
else
	cl $(WIN_CFLAGS) $(CPPFLAGS) /c build/cpu-unit.c /Fobuild/hw/cpu-unit.obj
endif
	lib /nologo /OUT:build/libcons32.a @build/lib.rsp
	$(ODIN) build simulator/desktop $(ODIN_FLAGS) $(ODIN_STYLE) -vet -o:speed -out:build/cons32-desktop.exe

.PHONY: windows-fixtures
windows-fixtures: build/memory-demo.c32u build/pairs-demo.c32n build/graphics-v2-fill.c32n \
                  build/devices-demo.c32n build/disk-read.c32n build/debugview/wait.c32n \
                  build/debugview/calls.c32n build/graphics-demo.c32n
