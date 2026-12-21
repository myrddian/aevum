# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Keep specialist objects independently linkable. The gc_ names are private
# between matching releases of CORE and the specialists.
MANAGED_LIBS = libpp libgfxcore libdraw libscene2 libtext
MANAGED_OBJECTS = $(addprefix build/,$(addsuffix .o,$(MANAGED_LIBS)))
MANAGED_HEADERS = $(foreach lib,$(MANAGED_LIBS),$(wildcard system/$(lib)/*.h))
G2_DRIVER_NAMES = g2_driver_open g2_glyphs g2_driver_glyph_rows g2_driver_glyph_fill g2_driver_glyph_move g2_glyph_load \
                  g2_driver_job_start g2_driver_job_poll g2_driver_job_finish \
                  g2_driver_pp_check g2_driver_compute g2_driver_compute_times \
                  g2_driver_words g2_driver_slot g2_driver_patch g2_driver_patch_commit g2_driver_commit \
                  g2_copper_commit g2_copper_disable \
                  g2_open g2_close g2_restore g2_caps g2_palette_set g2_font_read \
                  g2_frame_wait g2_frame_status g2_asset_alloc g2_asset_info g2_asset_free \
                  g2_asset_upload g2_driver_upload_rows g2_raw_begin g2_raw_stop g2_raw_result g2_raw_end

# The legacy list submitter and atlas uploader aren't called
# by the immediate driver. Export controls visibility but retains entire objects.
G2_DRIVER_SOURCES = $(filter-out system/libg2/atlas_upload.c system/libg2/submit.c,$(LIBG2_SOURCES)) \
                    system/libg2/flavour/release.c \
                    $(patsubst build/libgfx-objs/%.o,system/libgfx/%.c,$(filter-out %/target.o,$(LIBG2_SHARED)))
G2_DRIVER_HEADERS = $(wildcard system/libg2/*.h system/libgfx/*.h kernel/*.h kernel/include/*.h system/include/*.h)

# Keep the two target policies separate while sharing the same analysed driver.
build/libg2-driver-all.o: build/font8x16.h
build/libg2-driver-all.o: $(G2_DRIVER_SOURCES) $(G2_DRIVER_HEADERS) $(COMPILER_RUNTIME) build/cons32cc make/graphics-core.mk
	$(LIBGFX_CC) --compile-all -c -o $@ $(G2_DRIVER_SOURCES)

build/libg2-driver.o: build/libg2-driver-all.o build/libgfx-objs/target.o build/cons32-ld make/graphics-core.mk
	build/cons32-ld --library $(addprefix --export ,$(G2_DRIVER_NAMES)) -o $@ $(filter %.o,$^)

build/compat/libg2-driver.o: build/libg2-driver-all.o build/libgfx-objs/compat/target.o build/cons32-ld \
                            make/graphics-core.mk
	mkdir -p $(@D)
	build/cons32-ld --library $(addprefix --export ,$(G2_DRIVER_NAMES)) -o $@ $(filter %.o,$^)

.PHONY: v2-graphics compat-graphics
v2-graphics: build/libgfx.o build/libg2.o build/libg2-debug.o build/libg2-driver.o
compat-graphics: build/compat/libgfx.o build/compat/libg2.o build/compat/libg2-driver.o

libpp_exports = pp_repeat pp_endrep pp_emit_out pp_result pp_emit_i pp_emit_r pp_numeric pp_packed \
                pp_begin pp_emit pp_load_le pp_end pp_nop pp_dst pp_tex_lin pp_tex_aff pp_tex_reg \
                pp_tile_lin pp_tile_aff pp_spr_lin pp_spr_aff pp_alu_r pp_alu_i pp_key pp_out
libdraw_exports = draw_fill draw_line draw_copy draw_key draw_expand
libscene2_exports = scene_attach scene_rebind scene_set_scroll scene_set_sprite scene_set_position \
                    scene_set_positions scene_layer_program scene_sprite_program scene_begin_bands \
                    scene_render scene_detach
libtext_exports = text_open text_reload text_reserve text_set text_measure text_revision \
                  text_draw text_mask text_release text_close
libgfxcore_exports = core_glyphs core_glyph_rows core_glyph_fill core_glyph_move core_glyph_load \
                     core_copper_commit core_copper_disable \
                     core_open core_close core_restore core_caps core_status core_palette core_alloc \
                     core_release core_view core_view_info core_backbuffer core_subview core_drop_view \
                     core_upload core_begin core_compile core_begin_list core_submit_list core_drop_list \
                     core_job_start core_job_poll core_job_finish core_job_dma \
                     core_measure core_discard core_submit core_wait core_load core_store \
                     core_program core_drop_program core_bind core_drop_binding core_bind_surface \
                     core_bind_table core_palette_load \
                     core_bind_uniform core_bind_rows core_bind_remap core_begin_bands core_draw core_compute core_readback \
                     core_end_bands gc_context gc_context_id gc_frame gc_frame_id gc_epoch gc_gen \
                     gc_buffer gc_bytes gc_view gc_resource gc_borrow gc_font_read gc_mark \
                     gc_rollback gc_hook gc_defer_upload gc_in_bands gc_pp_finish gc_rectangle \
                     gc_line gc_expand gc_override gc_retain gc_unretain gc_capture gc_uncapture \
                     gc_note_scene gc_begin_opaque gc_layer gc_sprites gc_on_close gc_pin_status

define managed_library
build/managed/$(1).o: $(sort $(wildcard system/$(1)/*.c)) $(MANAGED_HEADERS) $(wildcard kernel/include/*.h) \
                      $(COMPILER_RUNTIME) build/cons32cc make/graphics-core.mk
	mkdir -p $$(@D)
	$(LIBGFX_CC) --compile-all -c -o $$@ $(sort $(wildcard system/$(1)/*.c))

build/$(1).o: build/managed/$(1).o build/cons32-ld make/graphics-core.mk
	build/cons32-ld --library $(addprefix --export ,$($(1)_exports)) -o $$@ $$<
endef
$(foreach lib,$(MANAGED_LIBS),$(eval $(call managed_library,$(lib))))

build/pp-test: tests/graphics/pp_test.c system/libpp/builder.c system/libpp/encoding.h \
               compiler/runtime/include/cons32_pp.h $(wildcard tests/components/gfx2_*.h) build/libcons32.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(C17_FLAGS) -Ihardware/devices -Itests/components \
	    -idirafter compiler/runtime/include $< system/libpp/builder.c build/libcons32.a -o $@

PP_GRAVITY := fpga/test/compact/pp_gravitas.c examples/graphics/gravitas/kernels.c
build/pp-replay: fpga/test/compact/pp_replay.c $(PP_GRAVITY) examples/graphics/gravitas/gravitas.h \
                 examples/graphics/afterglow/glow.h \
                 examples/graphics/afterglow/optics.h system/libpp/builder.c system/libpp/encoding.h \
                 compiler/runtime/include/cons32_pp.h $(wildcard tests/components/gfx2_*.h) build/libcons32.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(C17_FLAGS) -Ihardware/devices -Itests/components \
	    -idirafter compiler/runtime/include -idirafter kernel/include $< $(PP_GRAVITY) \
	    system/libpp/builder.c build/libcons32.a -o $@

.PHONY: test-pp-replay test-pp-packed
test-pp-packed:
	sh fpga/test/compact/packed.sh

test-pp-replay: build/pp-replay build/font8x16.bin build/GLOW.DAT build/GRAV.DAT
	sh fpga/test/compact/pp-replay.sh

build/draw-device: tests/graphics/draw_device.c system/libdraw/draw.c system/libgfxcore/transfer.c \
                   system/libgfxcore/load.c \
                   $(MANAGED_HEADERS) $(COMPILER_RUNTIME) $(wildcard tests/components/gfx2_*.h) build/libcons32.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(C17_FLAGS) -Ihardware/devices -Itests/components \
	    -idirafter compiler/runtime/include $(filter tests/graphics/%.c system/%.c %.a,$^) -o $@

GRAPHICS_GUEST = $(filter-out tests/graphics/pp_test.c tests/graphics/draw_device.c,$(wildcard tests/graphics/*.c))
build/managed-tests.o: $(GRAPHICS_GUEST) $(COMPILER_RUNTIME) $(KERNEL_HEADERS) build/cons32cc
	build/cons32cc --compile-all --isa=7 -c -I kernel/include -o $@ $(GRAPHICS_GUEST)

build/managed-tests: build/managed-tests.o $(MANAGED_OBJECTS) build/compat/libg2-driver.o build/libc.o build/cons32-ld
	build/cons32-ld --libc build/libc.o -o $@ $< $(MANAGED_OBJECTS) build/compat/libg2-driver.o

build/ppcheck: build/managed-tests.o $(MANAGED_OBJECTS) build/libg2-driver.o build/libc.o build/cons32-ld
	build/cons32-ld --libc build/libc.o -o $@ $< $(MANAGED_OBJECTS) build/libg2-driver.o

build/ppcheck.img: build/system-v2.img build/ppcheck build/cons32-disk
	cp $< $@.tmp
	build/cons32-disk $@.tmp put build/ppcheck /BIN/PPCHECK
	mv $@.tmp $@

build/v2-copy: tests/integration/kernel/v2_copy.c build/libgfx.o build/libg2.o build/libc.o \
               $(KERNEL_HEADERS) $(COMPILER_RUNTIME) build/cons32cc build/cons32-ld
	build/cons32cc --isa=7 -I kernel/include -o $@.o $<
	build/cons32-ld --libc build/libc.o -o $@ $@.o build/libgfx.o build/libg2.o

.PHONY: test-v2-copy
test: test-v2-copy
test-v2-copy: build/v2-copy build/shell.img build/kernel.c32n build/cons32-mcp build/cons32-disk
	python3 -B tests/integration/v2_copy.py

.PHONY: test-libpp test-gfxcore test-libdraw
test-libdraw: build/draw-device build/libdraw.o
	build/draw-device

test-libpp: build/pp-test build/libpp.o
	build/pp-test

test-gfxcore: build/managed-tests build/ppcheck.img build/kernel.c32n build/cons32-mcp build/cons32-disk
	PYTHONPATH=tests/integration python3 -B tests/graphics/run.py

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
