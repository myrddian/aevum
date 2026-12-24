# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Both images install /BIN/GUI. The V1 build links LIBGFX. GUI2 includes the same
# HolyC32 session with the CORE and LIBDRAW backend. The desktop images
# select SESSION=/BIN/GUI while shell.img retains SESSION=/BIN/SHELL.

# Compact programs use the console's generated rows from guest RAM.
SOFTWARE_FONT = system/include/software_font.h build/font8x16.h
build/libgfx-objs/v2_text.o build/libg2-objs/font.o: $(SOFTWARE_FONT)
build/system-objs/GUI.o build/system-objs/GUI2.o: $(SOFTWARE_FONT) build/font8x16_smooth.h

LIBGUI_NAMES = gui_open gui_open_kit gui_open_drawable gui_use_pixels gui_alive gui_resize gui_pixels gui_present gui_present_rect gui_present_pair gui_draw \
               gui_poll gui_close gui_ask gui_surface_load gui_surface_file gui_surface_free gui_surface_stock \
               gui_receive gui_wake gui_console_open gui_console_focus gui_console_close gui_console_detach \
               gui_clip_copy gui_clip_list gui_clip_read gui_clip_read_head gui_clip_clear

build/libgui-client.o: system/libgui/client.c system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libgui-console.o: system/libgui/console.c system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libgui-clipboard.o: system/libgui/clipboard.c system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libgui-exchange.o: system/libgui/exchange.c system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libgui-wake.o: system/libgui/wake.c system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libgui-ask.o: system/libgui/ask.c system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libgui-surface.o: system/libgui/surface.c system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/libgui.o: build/libgui-ask.o build/libgui-surface.o build/libgui-client.o build/libgui-console.o \
               build/libgui-clipboard.o build/libgui-exchange.o build/libgui-wake.o build/aevum-ld
	build/aevum-ld --library $(addprefix --export ,$(LIBGUI_NAMES)) -o $@ $(filter %.o,$^)

CREATE_FILES = system/create/world.h system/music/score.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME)

build/cart-%.o: system/create/%.c system/create/runtime.h system/create/cart.h $(CREATE_FILES) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/programs/CREATE: system/create/create.HC $(wildcard system/create/*.HC) $(CREATE_FILES) system/libkit/kit.h \
                       system/libkit/kit_window.h build/libkit.o build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -o build/create.o $<
	build/aevum-ld --libc build/libc.o -o $@ build/create.o build/libkit.o build/libgui.o

build/programs/MUSIC: system/music/music.HC system/include/aevum_block.h $(wildcard system/music/*.HC) system/music/score.h \
                     system/gui/paint.HC build/libgui.o build/libsnd.o build/libc.o build/aevumcc build/aevum-ld
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -o build/music.o $<
	build/aevum-ld --libc build/libc.o -o $@ build/music.o build/libgui.o build/libsnd.o

build/programs/PIXEL: system/pixel/pixel.HC system/gui/paint.HC $(wildcard system/pixel/*.HC) build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -o build/pixel.o $<
	build/aevum-ld --libc build/libc.o -o $@ build/pixel.o build/libgui.o

build/programs/PIXEL build/programs/MUSIC: $(SOFTWARE_FONT)

build/programs/SPRPLAY: examples/gui/sprplay.c build/compat/libgfx.o build/libc.o build/aevumcc build/aevum-ld
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -o build/sprplay.o $<
	build/aevum-ld --libc build/libc.o -o $@ build/sprplay.o build/compat/libgfx.o

build/programs/SWATCHES: examples/gui/swatches.c build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -o build/swatches.o $<
	build/aevum-ld --libc build/libc.o -o $@ build/swatches.o build/libgui.o

build/gui-probe: tests/integration/gui/client.c build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libgui.o

build/wake-probe: tests/integration/gui/wake.c build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libgui.o

build/clip-probe: tests/integration/gui/clipboard.c build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libgui.o

# CREATE runs on the V2 desktop (tests/integration/gui/create.py): its frame, resizing and quit prompt
# (studio), the desktop icon and the game's loan (desktop), typing, focus, the close box and the
# project checks (input), and a game in each language. test-create-replay (tests/gui/create_replay.py),
# the same screens drawn with lists as with pixels, takes about a minute and is in test-slow.
CREATE_TESTS = test-create-c test-create-hc test-create-lisp test-create-studio test-create-desktop test-create-input \
               test-create-diag
.PHONY: test-create $(CREATE_TESTS) test-create-replay
test-create: $(CREATE_TESTS)

build/compat/%.img: build/%.img build/compat/lispcart build/compat/libg2-driver.o build/aevum-disk
	cp $< $@.tmp
	build/aevum-disk $@.tmp write build/compat/libg2-driver.o /SYS/LIB/LIBG2DRV.O
	build/aevum-disk $@.tmp write build/compat/lispcart /SYS/LIB/LISPCART
	mv $@.tmp $@

$(filter-out test-create-diag,$(CREATE_TESTS)): test-create-%: build/aevum-mcp build/kernel.c32n build/aevum-disk build/compat/default.img \
                                build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/create.py $*

test-create-replay: build/aevum-mcp build/kernel.c32n build/aevum-disk build/compat/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/create_replay.py

# DiagParse, the Output pane's diagnostic parser, runs on the host.
test-create-diag: tests/integration/gui/diag_test.c system/create/diag.HC
	$(CC) $(C17_FLAGS) -o build/diag-test $<
	build/diag-test

# The drawlist library: a command format for drawing and its software executor. The test runs on the host.
DRAWLIST_NAMES = dl_clip dl_fill dl_style dl_style_font dl_text dl_copy dl_pixels dl_line dl_shape \
                 dl_triangle dl_surface dl_run dl_draw dl_check dl_shape_begin dl_shape_next dl_surface_find dl_surface_part
DRAWLIST_FILES = system/drawlist/drawlist.h system/drawlist/drawlist_internal.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME)

build/drawlist-%.o: system/drawlist/%.c $(DRAWLIST_FILES) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/drawlist.o: build/drawlist-encode.o build/drawlist-run.o build/drawlist-check.o build/drawlist-shape.o build/aevum-ld
	build/aevum-ld --library $(addprefix --export ,$(DRAWLIST_NAMES)) -o $@ $(filter %.o,$^)

.PHONY: test-drawlist
test: test-drawlist
DRAWLIST_SOURCES = $(wildcard system/drawlist/*.c)
test-drawlist: tests/integration/gui/drawlist_test.c tests/integration/gui/drawlist_shapes_test.c $(wildcard system/drawlist/*.h) $(DRAWLIST_SOURCES)
	$(CC) $(C17_FLAGS) -o build/drawlist-test $< $(DRAWLIST_SOURCES)
	build/drawlist-test
	$(CC) $(C17_FLAGS) -o build/drawlist-shapes-test tests/integration/gui/drawlist_shapes_test.c $(DRAWLIST_SOURCES)
	build/drawlist-shapes-test

# What an input event costs CREATE (tests/gui/create_bench.py): a measurement, not a test.
# A LIBKIT window whose queue is full when the desktop loses its image still gets the expose event.
.PHONY: test-expose-backlog
test: test-expose-backlog
test-expose-backlog: build/kit-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/compat/default.img \
                     build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/expose_backlog.py

.PHONY: bench-create
bench-create: build/aevum-mcp build/kernel.c32n build/aevum-disk build/compat/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/create_bench.py

# TERM against a text pane (tests/gui/term_bench.py): a measurement, in no test target.
.PHONY: bench-term
bench-term: build/aevum-mcp build/kernel.c32n build/aevum-disk build/compat/default.img \
            build/term-off/compat/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/term_bench.py

# Opening and resizing a large LIBKIT window and the RAM it takes: a measurement, in no test target.
.PHONY: bench-windows
bench-windows: build/aevum-mcp build/kernel.c32n build/compat/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/window_bench.py

.PHONY: test-music
test-music: build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img build/gui-v2.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/music.py

.PHONY: test-pixel
test-pixel: build/clip-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img build/gui-v2.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/pixel.py
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/studio.py

# The draw probe runs its lists itself as the reference, so it links the drawlist library.
build/draw-probe: tests/integration/gui/draw_client.c system/drawlist/drawlist.h system/libgui/protocol.h $(SOFTWARE_FONT) \
                  build/drawlist.o build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -I system/drawlist -I system/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/drawlist.o build/libgui.o

build/surface-probe: tests/integration/gui/surface_client.c system/drawlist/drawlist.h system/libgui/protocol.h \
                     $(SOFTWARE_FONT) build/drawlist.o build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -I system/drawlist -I system/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/drawlist.o build/libgui.o

# Surfaces, lines and shapes on DESKTOP (types 22 to 24).
.PHONY: test-gui-v2-surface
test-gui-v2-surface: build/surface-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img \
                     build/font8x16.bin build/TOOLBAR.ICN
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/surface.py

build/drawable-probe: tests/integration/gui/drawable_client.c system/drawlist/drawlist.h system/libgui/protocol.h \
                      $(SOFTWARE_FONT) build/font8x16_smooth.h build/drawlist.o build/libgui.o build/libc.o \
                      build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -I system/drawlist -I system/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/drawlist.o build/libgui.o

# Windows without images (type 25) on DESKTOP and refused on V1.
.PHONY: test-gui-v2-drawable
test-gui-v2-drawable: build/drawable-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img \
                      build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/drawable.py

# LIBGUI's calls and checks on both desktops, then draw lists (type 17) on the V2 desktop.
.PHONY: test-libgui
# draw.py boots TERM=OFF (R14): its smooth-pool tests need all five shade pairs free, and the boot
# TERMs hold one.
test-libgui: build/font8x16_smooth.bin build/kernel-supervisor.c32n build/gui-probe build/wake-probe build/draw-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img \
             build/gui-v2.img build/term-off/compat/default.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/client.py
	GUI_DESKTOP_IMAGE=build/term-off/compat/default.img PYTHONPATH=tests/integration \
	    python3 -B tests/integration/gui/draw.py

GUI_SOURCES = system/include/aevum_block.h system/libgui/protocol.h system/libobj/protocol.h system/drawlist/drawlist.h \
              $(wildcard system/gui/*.HC) $(wildcard system/gui/*.h)
GUI_THEMES = $(wildcard system/themes/*.THM)

build/system-objs/GUI.o: $(GUI_SOURCES) $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -o $@ system/gui/gui.HC

build/programs/GUI: build/system-objs/GUI.o build/compat/libgfx.o build/drawlist.o build/libc.o build/aevum-ld
	mkdir -p $(@D)
	build/aevum-ld --libc build/libc.o -o $@ $< build/compat/libgfx.o build/drawlist.o

build/desk_art.h: system/gui/workstation.py
	mkdir -p $(@D)
	python3 -B $< > $@.tmp
	mv $@.tmp $@

build/system-objs/GUI2.o: $(GUI_SOURCES) build/desk_art.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	mkdir -p $(@D)
	build/aevumcc --isa=7 -I kernel/include -o $@ system/gui/gui_v2.HC

GUI_V2_LIBS = build/libdraw.o build/libgfxcore.o build/compat/libg2-driver.o build/drawlist.o
build/programs/GUI2: build/system-objs/GUI2.o $(GUI_V2_LIBS) build/libc.o build/aevum-ld
	mkdir -p $(@D)
	build/aevum-ld --libc build/libc.o -o $@ $< $(GUI_V2_LIBS)

# LIBKIT's toolbar icons (system/libkit/icons.py, spec/abi/libgui-v1.md). Every desktop image
# derives from gui-v1.img or gui-v2.img, so each has /SYS/ICONS/TOOLBAR.ICN.
build/TOOLBAR.ICN: system/libkit/icons.py
	mkdir -p $(@D)
	python3 -B $< $@.tmp
	mv $@.tmp $@

build/gui-v1.img build/gui-v2.img: build/gui%.img: build/system%.img build/TOOLBAR.ICN build/aevum-disk
	cp $< $@.tmp
	printf 'SESSION=/BIN/GUI\nSERVICE=/BIN/OBJSERV\nUSER=USER\nTHEME=FRIENDLY\nTERM=OFF\n' > $@.cfg
	build/aevum-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	rm -f $@.cfg
	build/aevum-disk $@.tmp mkdir /SYS/ICONS
	build/aevum-disk $@.tmp put build/TOOLBAR.ICN /SYS/ICONS/TOOLBAR.ICN
	mv $@.tmp $@

build/desktop-v2.img: build/gui-v2.img build/aevum-disk
	cp $< $@.tmp
	printf 'SESSION=/BIN/GUI\nSERVICE=/BIN/OBJSERV\nUSER=USER\nTHEME=FRIENDLY\nDESKTOP=ON\nTERM=ON\n' > $@.cfg
	build/aevum-disk $@.tmp write $@.cfg /SYS/BOOT.CFG
	rm -f $@.cfg
	mv $@.tmp $@

# A copy of a desktop image with TERM=OFF (ruling R14), whose console windows are text panes. Only
# the suites that compare the desktop's exact geometry, pixels or rates, or that need GPU resources
# the boot TERMs hold, boot it; each says why beside its rule. The defaults stay TERM=ON.
build/term-off/%.img: build/%.img build/aevum-disk
	mkdir -p $(@D)
	cp $< $@.tmp
	build/aevum-disk $@.tmp get /SYS/BOOT.CFG $@.cfg
	sed 's/^TERM=ON$$/TERM=OFF/' $@.cfg > $@.off
	build/aevum-disk $@.tmp write $@.off /SYS/BOOT.CFG
	rm -f $@.cfg $@.off
	mv $@.tmp $@

.PHONY: run-gui-v1 run-gui-v2 run-gui-v2-tiled run-shell
run-shell: build/aevum-desktop build/kernel.c32n build/shell.img
	build/aevum-desktop --disk build/shell.img --disk-volatile build/kernel.c32n

run-gui: build/aevum-desktop build/kernel.c32n build/default.img
	build/aevum-desktop --disk build/default.img --disk-volatile build/kernel.c32n

run-gui-v1: build/aevum-desktop build/kernel.c32n build/gui-v1.img
	build/aevum-desktop --graphics emulator_1 --disk build/gui-v1.img --disk-volatile build/kernel.c32n

run-gui-v2: build/aevum-desktop build/kernel.c32n build/desktop-v2.img
	build/aevum-desktop --graphics v2 --disk build/desktop-v2.img --disk-volatile build/kernel.c32n

run-gui-v2-tiled: build/aevum-desktop build/kernel.c32n build/gui-v2.img
	build/aevum-desktop --graphics v2 --disk build/gui-v2.img --disk-volatile build/kernel.c32n

# The session program, its themes and chrome, its text panes, its layout, its command line, its pixel and
# scene panes, full-screen programs and switching themes, through MCP (tests/integration/gui).
GUI_V2_TESTS = $(addprefix test-gui-v2-,session text_pane layout route cmdline pixels fullscreen themes)
.PHONY: test-gui-v2 $(GUI_V2_TESTS)
test-gui-v2: $(GUI_V2_TESTS) test-gui-v2-desktop test-gui-v2-objects test-gui-v2-automation test-gui-demos \
             test-gui-demo-rates test-gui-v2-menus test-gui-v2-classes test-gui-v2-frame test-gui-v2-term-tile \
             test-gui-v2-kit-tall test-gui-v2-window-limit test-gui-v2-window-loan test-gui-v2-surface \
             test-gui-v2-patches test-gui-v2-drawable

# The global menu bar on the compact desktop, driven through the menu probe (make/kit.mk).
.PHONY: test-gui-v2-menus
test-gui-v2-menus: build/menu-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img \
                   build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/menus.py

# The tallest resizable windows on the compact desktop, above its taskbar, with the LIBGUI probe.
.PHONY: test-gui-v2-kit-tall
test-gui-v2-kit-tall: build/gui-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/kit_tall.py

# DESKTOP's window limit and what it does when the windows' pictures fill the video memory. The second,
# which goes on while that or the kernel's ports are short, is part of make test-slow.
.PHONY: test-gui-v2-window-limit test-gui-v2-window-room
test-gui-v2-window-limit: build/aevum-mcp build/kernel.c32n build/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/window_limit.py

# Windows that do not show while a full-screen program has the display.
.PHONY: test-gui-v2-window-loan
test-gui-v2-window-loan: build/aevum-mcp build/kernel.c32n build/default.img build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/window_loan.py

build/port-probe: tests/integration/gui/port_probe.c $(KERNEL_HEADERS) build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o

test-gui-v2-window-room: build/port-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img \
                         build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/window_room.py

# Several patches of one window in one frame, more than the packed upload holds.
build/patch-probe: tests/integration/gui/patch_probe.c build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libgui.o

.PHONY: test-gui-v2-patches
test-gui-v2-patches: build/patch-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img \
                     build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/patches.py

# A LIBKIT window that fills a tile of the tiled MAIN frame: the menu probe as /BIN/TERM (make/kit.mk).
.PHONY: test-gui-v2-term-tile
test-gui-v2-term-tile: build/menu-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v2.img \
                       build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/term_tile.py

# CREATE's chrome, read back from the raster, draws with the theme's 16 roles only, under FRIENDLY and WORK.
.PHONY: test-gui-v2-frame
test-gui-v2-frame: build/aevum-mcp build/kernel.c32n build/aevum-disk build/compat/default.img build/TOOLBAR.ICN \
                   build/font8x16.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/kit_frame.py

.PHONY: test-gui-demo-rates
test-gui-demo-rates: build/aevum-mcp build/kernel.c32n build/default.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/demo_rates.py

.PHONY: test-gui-demos
test-gui-demos: build/aevum-mcp build/kernel.c32n build/default.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/demos.py

.PHONY: test-gui-v2-automation
test-gui-v2-automation: build/aevum-mcp build/kernel.c32n build/desktop-v2.img build/font8x16.bin \
                        build/font8x16_smooth.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/automation.py

OBJECTS_TESTS = $(addprefix test-gui-v2-objects-,opening sessions folders)
.PHONY: test-gui-v2-objects $(OBJECTS_TESTS)
test-gui-v2-objects: $(OBJECTS_TESTS)
$(OBJECTS_TESTS): test-gui-v2-objects-%: build/aevum-mcp build/kernel.c32n build/aevum-disk build/desktop-v2.img \
                  build/font8x16.bin build/font8x16_smooth.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/objects.py $*

DRAG_DEPS = build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui.img
.PHONY: bench-gui-drag test-gui-drag
bench-gui-drag: $(DRAG_DEPS)
	PYTHONPATH=tests/integration python3 -B tests/gui/drag.py $(DRAG_ARGS)

# damage.py boots TERM=OFF (R14): it compares the boot window's exact geometry, console size and the
# damage it leaves. drag.py writes its own BOOT.CFG, with no TERM= line, so it has text panes too.
test-gui-drag: $(DRAG_DEPS) build/gui-probe build/term-off/gui.img
	PYTHONPATH=tests/integration python3 -B tests/gui/drag.py --check
	PYTHONPATH=tests/integration python3 -B tests/gui/drag.py --live --check
	GUI_DESKTOP_IMAGE=build/term-off/gui.img PYTHONPATH=tests/integration python3 -B tests/gui/damage.py

test-gui-v2: test-gui-drag

build/gui-console-load.o: tests/gui/console_load.c $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -o $@ $<

build/gui-console-load: build/gui-console-load.o build/libc.o build/aevum-ld
	build/aevum-ld --libc build/libc.o -o $@ $<

COMPACT_GUI_DEPS = build/aevum-mcp build/kernel.c32n build/default.img build/aevum-disk build/gui-console-load
.PHONY: test-compact-gui bench-compact-gui bench-compact-music
# compact.py and scrollback.py boot TERM=OFF (R14): compact.py compares the boot window's geometry,
# console size and raster, and scrollback.py drives the text pane's own scrollback. shadows.py and
# compact_handoff.py run on default.img, TERM=ON, and assert that no GPU upload is refused.
test-compact-gui: $(COMPACT_GUI_DEPS) build/font8x16.bin build/term-off/default.img
	GUI_DESKTOP_IMAGE=build/term-off/default.img PYTHONPATH=tests/integration python3 -B tests/gui/compact.py
	GUI_DESKTOP_IMAGE=build/term-off/default.img PYTHONPATH=tests/integration python3 -B tests/gui/scrollback.py
	PYTHONPATH=tests/integration python3 -B tests/gui/shadows.py
	PYTHONPATH=tests/integration python3 -B tests/gui/compact_handoff.py

bench-compact-gui: $(COMPACT_GUI_DEPS)
	PYTHONPATH=tests/integration python3 -B tests/gui/compact_bench.py

bench-compact-music: $(COMPACT_GUI_DEPS)
	PYTHONPATH=tests/integration python3 -B tests/gui/music_bench.py

# Keep the historical glyph-plane checks alongside the raster-only session. Its desktop run boots
# TERM=OFF (R14): it compares the boot window's titles, console ids and sizes, and pixels, at exact
# places. The shell image's launch of the desktop runs with TERM=ON.
.PHONY: test-gui-v2-desktop
test-gui-v2-desktop: test-compact-gui build/aevum-mcp build/kernel.c32n $(DESKTOP_IMAGES) build/shell.img \
                     build/term-off/default.img
	GUI_DESKTOP_IMAGE=build/term-off/default.img PYTHONPATH=tests/integration \
	    python3 -B tests/integration/gui/desktop.py

$(GUI_V2_TESTS): test-gui-v2-%: build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v2.img
	GRAPHICS_ARGS="--graphics emulator_2" sh tests/integration/gui/$*.sh \
	    build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v2.img

.PHONY: test-gui-v1
test-gui: test-gui-v2 test-gui-v1
test-gui-v1: export GRAPHICS_ARGS = --graphics emulator_1
test-gui-v1: build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/session.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/text_pane.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/layout.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/route.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/cmdline.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/pixels.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/fullscreen.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	sh tests/integration/gui/themes.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img

# The GUI's frame costs, measured and reported, never checked (tests/gui/bench.sh). Not part of
# make test.
.PHONY: bench-gui-v1
bench-gui-v1: build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img
	GRAPHICS_ARGS="--graphics emulator_1" sh tests/gui/bench.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v1.img

bench-gui: export GRAPHICS_ARGS = --graphics v2
bench-gui: build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v2.img
	sh tests/gui/bench.sh build/aevum-mcp build/kernel.c32n build/aevum-disk build/gui-v2.img

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
