# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# PROPS, the Properties window of a desktop object (system/props), a LIBKIT program. It is /BIN/PROPS on
# system-v2.img, so on every image with the V2 desktop.

PROPS_OBJS = build/props-props.o build/props-view.o build/props-entry.o

build/props-%.o: system/props/%.c system/props/props.h system/gui/desktop_protocol.h $(LIBKIT_HEADERS) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -o $@ $<

build/programs/PROPS: $(PROPS_OBJS) build/libkit.o build/libgui.o build/libc.o build/aevum-ld
	mkdir -p $(@D)
	build/aevum-ld --libc build/libc.o -o $@ $(PROPS_OBJS) build/libkit.o build/libgui.o

build/entry-client.o: tests/integration/gui/entry_client.c system/props/props.h system/gui/desktop_protocol.h \
                      $(LIBKIT_HEADERS) build/aevumcc
	build/aevumcc --isa=7 -I kernel/include -I system/libkit -o $@ $<

build/entry-client: build/entry-client.o build/props-entry.o build/libc.o build/aevum-ld
	build/aevum-ld --libc build/libc.o -o $@ build/entry-client.o build/props-entry.o

# The object menu and the Properties window on the V2 desktop.
PROPS_TESTS = $(addprefix test-gui-v2-props-,editing windows objects)
.PHONY: test-gui-v2-props $(PROPS_TESTS)
test-gui-v2: test-gui-v2-props test-gui-v2-object-menu
test-gui-v2-props: $(PROPS_TESTS)
$(PROPS_TESTS): test-gui-v2-props-%: build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img \
                build/font8x16.bin build/font8x16_smooth.bin build/entry-client
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/props.py $*

.PHONY: test-gui-v2-object-menu
test-gui-v2-object-menu: build/aevum-mcp build/kernel.c32n build/aevum-disk build/default.img build/font8x16.bin \
                         build/font8x16_smooth.bin
	PYTHONPATH=tests/integration python3 -B tests/integration/gui/object_menu.py

# The time the menu and the window take: a measurement, in no test target.
.PHONY: bench-object-menu
bench-object-menu: build/aevum-mcp build/kernel.c32n build/default.img build/font8x16.bin build/font8x16_smooth.bin
	PYTHONPATH=tests/integration python3 -B tests/gui/object_bench.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
