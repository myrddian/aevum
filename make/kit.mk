# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# LIBKIT: the GUI object toolkit. Its probe draws on an in-memory canvas with no desktop, then runs
# again as a desktop client for the theme-changed event.

LIBKIT_NAMES = kit_register kit_create kit_destroy kit_measure kit_place kit_draw kit_event kit_get kit_set kit_query \
               kit_notify kit_fill kit_fill_color kit_bevel kit_text kit_icon kit_canvas_pixels kit_line kit_shape \
               kit_triangle kit_surface kit_decode kit_theme_load kit_theme_parse kit_text_styled \
               kit_stack_add kit_split_set kit_tabs_add kit_tabs_select kit_tabs_remove \
               kit_iconbar_add kit_iconbar_separator kit_iconbar_enable kit_status_text kit_status_field \
               kit_tree_add kit_tree_expand kit_list_clear kit_list_add \
               kit_table_rows kit_table_columns kit_table_sorted kit_table_mark kit_table_row_at kit_table_row_area kit_popup_open \
               kit_window_open kit_window_open_status kit_window_root kit_window_step kit_window_owed \
               kit_window_input kit_window_inputs kit_window_damage \
               kit_window_overlay kit_window_resizer kit_window_modal kit_dialog_open kit_dialog_panel kit_file_dialog \
               kit_window_theme kit_window_gui kit_window_close kit_window_scoped kit_damage \
               kit_window_scroll kit_scroll kit_window_draw_mode kit_window_drawer \
               kit_menu_begin kit_menu_title kit_menu_item kit_menu_separator kit_menu_send kit_menu_enable

LIBKIT_HEADERS = system/libkit/kit.h system/libkit/kit_window.h system/libkit/kit_internal.h system/libkit/window_state.h system/libkit/table_state.h system/libgui/protocol.h $(KERNEL_HEADERS) $(COMPILER_RUNTIME)

build/libkit-canvas.o: system/libkit/canvas.c $(LIBKIT_HEADERS) system/include/software_font.h build/font8x16.h build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -o $@ $<

build/libkit-record.o build/libkit-paint.o build/libkit-shapes.o: system/drawlist/drawlist.h

build/libkit-%.o: system/libkit/%.c $(LIBKIT_HEADERS) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -I system/libgui -o $@ $<

build/libkit.o: build/libkit-object.o build/libkit-canvas.o build/libkit-event.o build/libkit-theme.o build/libkit-container.o \
                build/libkit-stack.o build/libkit-split.o build/libkit-tabs.o build/libkit-label.o build/libkit-button.o \
                build/libkit-iconbar.o build/libkit-tooltip.o build/libkit-scrollbar.o build/libkit-status.o \
                build/libkit-rows.o build/libkit-tree.o build/libkit-list.o build/libkit-textfield.o \
                build/libkit-table.o build/libkit-table_draw.o build/libkit-popup.o \
                build/libkit-dialog.o build/libkit-folderlist.o build/libkit-filedialog.o \
                build/libkit-window.o build/libkit-paint.o build/libkit-damage.o build/libkit-menu.o \
                build/libkit-record.o build/libkit-shapes.o build/drawlist.o build/aevum-ld
	build/aevum-ld --library $(addprefix --export ,$(LIBKIT_NAMES)) -o $@ $(filter %.o,$^)

KIT_PROBE_PARTS = containers controls views table routing window damage scroll record styled lists dialogs edges resize sizing \
                  expose query
KIT_PROBE_OBJS = $(foreach part,$(KIT_PROBE_PARTS),build/kit-probe-$(part).o)

build/kit-probe-%.o: tests/integration/gui/kit_probe_%.c tests/integration/gui/kit_probe.h $(LIBKIT_HEADERS) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -o $@ $<

# The record probe runs lists itself, so the probe links the drawlist library, which libkit.o keeps private.
build/kit-probe-record.o build/kit-probe-lists.o build/kit-probe-styled.o: system/drawlist/drawlist.h system/include/software_font.h build/font8x16.h

build/kit-probe: tests/integration/gui/kit_probe.c tests/integration/gui/kit_probe.h $(KIT_PROBE_OBJS) $(LIBKIT_HEADERS) \
                 build/libkit.o build/drawlist.o build/libgui.o build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -o $@.o tests/integration/gui/kit_probe.c
	build/aevum-ld --libc build/libc.o -o $@ $@.o $(KIT_PROBE_OBJS) build/libkit.o build/drawlist.o build/libgui.o

# The global menu bar's probe (tests/integration/gui/menus.py): a toolkit window that sends menus
# and prints the commands and characters it gets.
build/menu-probe: tests/integration/gui/menu_probe.c $(LIBKIT_HEADERS) build/libkit.o build/libgui.o build/libobj.o \
                  build/libc.o build/aevumcc build/aevum-ld
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -I system/libgui -o $@.o tests/integration/gui/menu_probe.c
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libkit.o build/libgui.o build/libobj.o

.PHONY: test-libkit
test-libkit: build/kit-probe build/aevum-mcp build/kernel.c32n build/aevum-disk build/shell.img build/gui-v2.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/kit.py

# A LIBKIT program that CC, LD and MAKE build on the machine from /SRC/KIT, then used on the desktop.
.PHONY: test-libkit-build
test-suites: test-libkit-build
test-libkit-build: build/aevum-mcp build/kernel.c32n build/gui-v2.img
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/kit_build.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
