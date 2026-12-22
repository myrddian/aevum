/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_PLATFORM_H
#define AEVUM_PLATFORM_H

/* The AEVUM platform: device registers and windows (spec/devices/mmio-v8.md),
 * the text console and the Print helper. Plain C: every register is a __device pointer, and every
 * device memory window, which the CPU and the devices both write, a volatile one
 * (spec/lang/c-builtins-v1.md#source-tags). Another compiler reads the tags as volatile. */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifndef __AEVUM__
#define __device volatile
#define __shared volatile
#endif

/* Video (v1). */
#define AEVUM_FRAMEBUFFER ((volatile uint8_t *)0xF0000000)
#define AEVUM_PALETTE ((volatile uint32_t *)0xF0050000)

/* Input FIFO (v1, character events added by v2). */
#define AEVUM_INPUT_COUNT ((__device uint32_t *)0xF0051000)
#define AEVUM_INPUT_POP ((__device uint32_t *)0xF0051004)
#define AEVUM_INPUT_DROPPED ((__device uint32_t *)0xF0051008)

/* Console event types the kernel queues itself (spec/abi/kernel-v6.md#console-events), beside the
 * FIFO's: a resize, width in bits 7:0 and height in bits 15:8, and a graphics event. */
#define AEVUM_EVENT_RESIZE 8
#define AEVUM_EVENT_GRAPHICS 9

/* Events that the desktop sends a window (LIBKIT decodes them): a menu command in bits 23:0, a surface
 * resize with the width in bits 10:0 and the height in bits 20:11, a theme change and a resizable
 * window's close request with no payload, and a change of keyboard focus, bit 0 set when gained. */
#define AEVUM_EVENT_MENU 10
#define AEVUM_EVENT_SURFACE 11
#define AEVUM_EVENT_THEME 12
#define AEVUM_EVENT_CLOSE 13
#define AEVUM_EVENT_FOCUS 14

/* Timer n (0 or 1): period, remaining, expiry bit. */
#define AEVUM_TIMER_PERIOD(n) ((__device uint32_t *)(0xF0052000 + 16 * (n)))
#define AEVUM_TIMER_REMAINING(n) ((__device uint32_t *)(0xF0052004 + 16 * (n)))
#define AEVUM_TIMER_EXPIRED(n) ((__device uint32_t *)(0xF0052008 + 16 * (n)))

/* Block medium (v2): sector buffer, LBA, status and command. */
#define AEVUM_DISK_BUFFER ((volatile uint8_t *)0xF0054000)
#define AEVUM_DISK_LBA ((__device uint32_t *)0xF0054200)
#define AEVUM_DISK_STATUS ((__device uint32_t *)0xF0054204)
#define AEVUM_DISK_COMMAND ((__device uint32_t *)0xF0054208)
#define AEVUM_DISK_SECTORS ((__device uint32_t *)0xF005420C)

/* Binary mailbox. */
#define AEVUM_MAILBOX_STATUS ((__device uint32_t *)0xF0055000)
#define AEVUM_MAILBOX_RECEIVE ((__device uint32_t *)0xF0055004)
#define AEVUM_MAILBOX_SEND ((__device uint32_t *)0xF0055008)

/* Text mode (v2). MODE: 0 framebuffer, 1 text, 2 text over the framebuffer. CURSOR: x in bits
 * 7:0, y in bits 15:8. */
#define AEVUM_MODE ((__device uint32_t *)0xF0056000)
#define AEVUM_CURSOR ((__device uint32_t *)0xF0056004)
#define AEVUM_CURSOR_STYLE ((__device uint32_t *)0xF0056008)
#define AEVUM_TEXT_RAM ((volatile uint8_t *)0xF0057000)
#define AEVUM_FONT_RAM ((volatile uint8_t *)0xF0059000)

/* Interrupt controller (v3). */
#define AEVUM_IRQ_PENDING ((__device uint32_t *)0xF005A000)
#define AEVUM_IRQ_ENABLE ((__device uint32_t *)0xF005A004)
#define AEVUM_IRQ_ACK ((__device uint32_t *)0xF005A008)
#define AEVUM_IRQ_SOUND (1u << 5)
#define AEVUM_IRQ_VBLANK (1u << 6)
#define AEVUM_IRQ_BLIT (1u << 7)
/* Graphics V2 (peripherals v14): set at every frame start and at every publication. */
#define AEVUM_IRQ_FRAME_START (1u << 9)
#define AEVUM_IRQ_FRAME_PUBLISHED (1u << 10)

/* SYSTEM_FEATURES (peripherals v12), global offset 018 of the CPU control aperture. Bit 3 reports
 * the Graphics V2 device of peripherals v14. */
#define AEVUM_SYSTEM_FEATURES ((const __device uint32_t *)0xF005E018)
#define AEVUM_FEATURE_GRAPHICS_V2 8u
/* Bit 4 reports the I/O adapter of peripherals v15, whose registers follow the disk's. Its TARGET,
 * CDB words and ISSUE take writes; STATE, SCSI_STATUS and RESIDUE are read-only. */
#define AEVUM_FEATURE_ADAPTER 16u
#define AEVUM_SCSI_TARGET ((__device uint32_t *)0xF0054210)
#define AEVUM_SCSI_CDB0 ((__device uint32_t *)0xF0054214)
#define AEVUM_SCSI_CDB1 ((__device uint32_t *)0xF0054218)
#define AEVUM_SCSI_CDB2 ((__device uint32_t *)0xF005421C)
#define AEVUM_SCSI_ISSUE ((__device uint32_t *)0xF0054220)
#define AEVUM_SCSI_STATE ((__device uint32_t *)0xF0054224)
#define AEVUM_SCSI_STATUS ((__device uint32_t *)0xF0054228)
#define AEVUM_SCSI_RESIDUE ((__device uint32_t *)0xF005422C)

/* Sound (v3): 2 MiB private sample RAM and 44,100 stereo frames per second. */
#define AEVUM_SOUND_SRAM_ADDR ((__device uint32_t *)0xF005B000)
#define AEVUM_SOUND_SRAM_DATA ((__device uint32_t *)0xF005B004)
#define AEVUM_SOUND_MASTER_VOLUME ((__device uint32_t *)0xF005B008)
#define AEVUM_SOUND_STATUS ((__device uint32_t *)0xF005B00C)
#define AEVUM_SOUND_FILTER_CUTOFF ((__device uint32_t *)0xF005B010)
#define AEVUM_SOUND_FILTER_RESONANCE ((__device uint32_t *)0xF005B014)
#define AEVUM_SOUND_FILTER_MODE ((__device uint32_t *)0xF005B018)
#define AEVUM_SOUND_FILTER_LOW_PASS (1u << 0)
#define AEVUM_SOUND_FILTER_BAND_PASS (1u << 1)
#define AEVUM_SOUND_FILTER_HIGH_PASS (1u << 2)

/* Sample channel n (0 to 7). RATE counts 16.16 points per output frame. */
#define AEVUM_CHANNEL_START(n) ((__device uint32_t *)(0xF005B100u + 64 * (n)))
#define AEVUM_CHANNEL_LENGTH(n) ((__device uint32_t *)(0xF005B104u + 64 * (n)))
#define AEVUM_CHANNEL_LOOP_START(n) ((__device uint32_t *)(0xF005B108u + 64 * (n)))
#define AEVUM_CHANNEL_LOOP_LENGTH(n) ((__device uint32_t *)(0xF005B10Cu + 64 * (n)))
#define AEVUM_CHANNEL_RATE(n) ((__device uint32_t *)(0xF005B110u + 64 * (n)))
#define AEVUM_CHANNEL_VOLUME(n) ((__device uint32_t *)(0xF005B114u + 64 * (n)))
#define AEVUM_CHANNEL_PAN(n) ((__device uint32_t *)(0xF005B118u + 64 * (n)))
#define AEVUM_CHANNEL_CONTROL(n) ((__device uint32_t *)(0xF005B11Cu + 64 * (n)))
#define AEVUM_CHANNEL_POSITION(n) ((const __device uint32_t *)(0xF005B120u + 64 * (n)))
#define AEVUM_CHANNEL_PLAY (1u << 0)
#define AEVUM_CHANNEL_16_BIT (1u << 1)
#define AEVUM_CHANNEL_IRQ (1u << 2)
#define AEVUM_CHANNEL_FILTER (1u << 3)

/* Synth voice n (0 to 7). FREQ is a 24-bit phase increment per frame. */
#define AEVUM_VOICE_FREQ(n) ((__device uint32_t *)(0xF005B400u + 64 * (n)))
#define AEVUM_VOICE_PULSE_WIDTH(n) ((__device uint32_t *)(0xF005B404u + 64 * (n)))
#define AEVUM_VOICE_CONTROL(n) ((__device uint32_t *)(0xF005B408u + 64 * (n)))
#define AEVUM_VOICE_ATTACK_DECAY(n) ((__device uint32_t *)(0xF005B40Cu + 64 * (n)))
#define AEVUM_VOICE_SUSTAIN_RELEASE(n) ((__device uint32_t *)(0xF005B410u + 64 * (n)))
#define AEVUM_VOICE_VOLUME(n) ((__device uint32_t *)(0xF005B414u + 64 * (n)))
#define AEVUM_VOICE_PAN(n) ((__device uint32_t *)(0xF005B418u + 64 * (n)))
#define AEVUM_VOICE_ROUTE(n) ((__device uint32_t *)(0xF005B41Cu + 64 * (n)))
#define AEVUM_VOICE_ENV(n) ((const __device uint32_t *)(0xF005B420u + 64 * (n)))
#define AEVUM_VOICE_OSC(n) ((const __device uint32_t *)(0xF005B424u + 64 * (n)))
#define AEVUM_VOICE_GATE (1u << 0)
#define AEVUM_VOICE_SYNC (1u << 1)
#define AEVUM_VOICE_RING (1u << 2)
#define AEVUM_VOICE_TEST (1u << 3)
#define AEVUM_VOICE_TRIANGLE (1u << 4)
#define AEVUM_VOICE_SAW (1u << 5)
#define AEVUM_VOICE_PULSE (1u << 6)
#define AEVUM_VOICE_NOISE (1u << 7)
#define AEVUM_VOICE_FILTER (1u << 0)

/* Graphics (v4). The 16-word sprite descriptors and BG1 matrix are indexed by word. */
#define AEVUM_VIDEO_STATUS ((__device uint32_t *)0xF005C000)
#define AEVUM_VIDEO_SUBMIT ((__device uint32_t *)0xF005C004)
#define AEVUM_VIDEO_FRAME ((__device uint32_t *)0xF005C008)
#define AEVUM_VIDEO_PUBLISHED ((__device uint32_t *)0xF005C00C)
#define AEVUM_VIDEO_RASTER ((__device uint32_t *)0xF005C010)
#define AEVUM_VIDEO_SCENE_SIZE ((__device uint32_t *)0xF005C014)
#define AEVUM_VIDEO_BACKDROP ((__device uint32_t *)0xF005C018)
#define AEVUM_VIDEO_SPRITE_RESULT ((__device uint32_t *)0xF005C01C)
#define AEVUM_VIDEO_SPRITE_SAMPLES ((__device uint32_t *)0xF005C020)
#define AEVUM_VIDEO_RENDER_EDGES ((__device uint32_t *)0xF005C024)
#define AEVUM_BG_CONTROL(n) ((__device uint32_t *)(0xF005C040u + 32 * (n)))
#define AEVUM_BG_SCROLL(n) ((__device uint32_t *)(0xF005C044u + 32 * (n)))
#define AEVUM_BG1_MATRIX ((__device uint32_t *)0xF005C068)
#define AEVUM_BG1_REF_X ((__device uint32_t *)0xF005C078)
#define AEVUM_BG1_REF_Y ((__device uint32_t *)0xF005C07C)
#define AEVUM_PRESENT_CONTROL ((__device uint32_t *)0xF005C080)
#define AEVUM_PRESENT_ORIGIN ((__device uint32_t *)0xF005C084)
#define AEVUM_PRESENT_CLIP_ORIGIN ((__device uint32_t *)0xF005C088)
#define AEVUM_PRESENT_CLIP_SIZE ((__device uint32_t *)0xF005C08C)
#define AEVUM_PRESENT_KEY ((__device uint32_t *)0xF005C090)

/* The glyph plane (peripherals v10): registers latched at vertical blank, a 128 × 96 map of
 * 32-bit cells with a 512-byte row stride, and 32 KiB of 1-bit glyph rows. */
#define AEVUM_GLYPH_CONTROL ((__device uint32_t *)0xF005C0F0)
#define AEVUM_GLYPH_FONT ((__device uint32_t *)0xF005C0F4)
#define AEVUM_GLYPH_ORIGIN ((__device uint32_t *)0xF005C0F8)
#define AEVUM_GLYPH_MAP ((volatile uint32_t *)0xF02A0000)
#define AEVUM_GLYPH_RAM ((volatile uint8_t *)0xF02B0000)
#define AEVUM_GLYPH_COLUMNS 128u
#define AEVUM_GLYPH_ROWS 96u
#define AEVUM_GLYPH_RAM_BYTES 32768u

#define AEVUM_HIRES_FRAMEBUFFER ((volatile uint8_t *)0xF0100000)
#define AEVUM_TILE_RAM ((volatile uint8_t *)0xF0200000)
#define AEVUM_MAP(n) ((volatile uint16_t *)(0xF0240000u + 0x8000u * (n)))
#define AEVUM_SCENE_PALETTE ((volatile uint32_t *)0xF0252000)
#define AEVUM_SPRITE(n) ((volatile uint32_t *)(0xF0250000u + 64 * (n)))

/* RAM size (v5): the bytes of RAM, a multiple of 1 MiB from 16 MiB. Read-only, whole words. */
#define AEVUM_RAM_SIZE ((const __device uint32_t *)0xF005D000)

/* The value macros a program passes (Stage 8 ruling K19). Box sizes are in pixels. */
#include <aevum_gfx_values.h>

#define AEVUM_BOX_SIZE(w, h)                                                                       \
    ((((uint32_t)(w) - 1u) & 0x7FFu) | ((((uint32_t)(h) - 1u) & 0x7FFu) << 16))

#include <aevum_copper_blitter.h>

#define AEVUM_TEXT_COLUMNS 80
#define AEVUM_TEXT_ROWS 30

/* The heap. start.c sets it up from the layout symbol __heap_start up to 00BFFFFF. */
void aevum_heap_init(void *start, void *end);

/* A heap instance for the same allocator. malloc, free, calloc and realloc work on the heap that
 * aevum_heap_init sets up; the aevum_heap_ calls work on the heap given, which
 * aevum_heap_create sets up on [start, end). The fields are the allocator's own. */
typedef struct AevumHeap {
    char *start;
    char *top;
    char *end;
    char *search_start;
    void *last_block;
} AevumHeap;

void aevum_heap_create(AevumHeap *heap, void *start, void *end);
void *aevum_heap_alloc(AevumHeap *heap, size_t size);
void aevum_heap_free(AevumHeap *heap, void *ptr);
void *aevum_heap_calloc(AevumHeap *heap, size_t count, size_t size);
void *aevum_heap_realloc(AevumHeap *heap, void *ptr, size_t size);

/* The bytes a heap spans and the bytes of its blocks in use, headers included, for the heap
 * given or, for NULL, the one malloc uses. */
void aevum_heap_usage(const AevumHeap *heap, uint32_t *total, uint32_t *used);

/* A buddy heap over runs of 4 KiB pages (spec/abi/kernel-v2.md#task-heaps), which the C
 * library's heap uses. Each run is an arena: a side table, whole pages of one byte for each 16 bytes
 * of the roots that follow it, then power-of-two roots. A block is a power of two from 16 bytes,
 * with no header, as its order is in the table. When no block fits, grow is asked for a new arena
 * of pages pages and returns its base, or 0 for none. A request over 512 KiB takes its own run of
 * exactly its pages instead. give returns a run that is wholly free again, except the first. A
 * heap made with grow and give NULL never grows, and the two may be set later, together. bad,
 * NULL from create and set like them, hears of misuse: a free or realloc of a pointer that is
 * neither a live block nor a large run. The heap then changes nothing, and bad may end the
 * program. lock and unlock, which do nothing from create and are set like bad but never NULL,
 * are held by calloc and realloc around their heap work but not their clear or copy; alloc and
 * free leave locking to the caller. The fields are the allocator's own. */
#define AEVUM_BUDDY_ARENAS 64u
#define AEVUM_BUDDY_ORDERS 25u /* block orders 4 (16 bytes) to 28 (256 MiB) */

typedef uint32_t (*AevumBuddyGrow)(uint32_t pages);
typedef void (*AevumBuddyGive)(uint32_t base);
typedef void (*AevumBuddyBad)(void);
typedef void (*AevumBuddyLock)(void);

/* One run: its base and pages, 0 for an empty slot, the pages of its side table, the bytes of its
 * blocks in use and whether it is a large request's own run, which has no table. Slot 0 is the
 * first arena. */
typedef struct AevumBuddyArena {
    uint32_t base;
    uint32_t pages;
    uint32_t table;
    uint32_t used;
    uint32_t large;
} AevumBuddyArena;

typedef struct AevumBuddy {
    void *free_blocks[AEVUM_BUDDY_ORDERS];
    AevumBuddyArena arenas[AEVUM_BUDDY_ARENAS];
    uint32_t slots; /* the arena slots in use or used before; those above hold nothing */
    uint32_t grown; /* arenas held besides the first and the large runs */
    uint32_t large; /* large runs held */
    AevumBuddyGrow grow;
    AevumBuddyGive give;
    AevumBuddyBad bad;
    AevumBuddyLock lock;
    AevumBuddyLock unlock;
} AevumBuddy;

void aevum_buddy_create(AevumBuddy *heap, void *base, uint32_t pages, AevumBuddyGrow grow,
                         AevumBuddyGive give);
void *aevum_buddy_alloc(AevumBuddy *heap, size_t size);
void aevum_buddy_free(AevumBuddy *heap, void *ptr);
void *aevum_buddy_calloc(AevumBuddy *heap, size_t count, size_t size);
void *aevum_buddy_realloc(AevumBuddy *heap, void *ptr, size_t size);

/* The bytes that the live block or large run at ptr holds, at least the size it was asked for.
 * A pointer that names neither is misuse: it calls bad and returns 0. */
size_t aevum_buddy_size(AevumBuddy *heap, const void *ptr);

/* The bytes of the heap's runs, side tables included, and the bytes of its blocks in use, a large
 * request counting its whole run. */
void aevum_buddy_usage(const AevumBuddy *heap, uint32_t *total, uint32_t *used);

/* The text console writes CP437 bytes into text RAM at a cursor. It handles '\n' (next line),
 * '\r' (column 0), '\t' (next multiple of 8) and '\b' (one column left, no erase). A character
 * written in the last column moves the cursor to the start of the next line at once. Past the
 * last row the screen scrolls up one row. */
void aevum_console_init(void); /* MODE 1, clear the screen, cursor to 0,0, attribute 0x07 */
void aevum_set_attr(uint8_t attr);
void aevum_putc(int c);
void aevum_puts(const char *s); /* no newline is added */
void aevum_goto(int x, int y);  /* moves the cursor; a cell off the screen changes nothing */
void aevum_clear(void);         /* blanks every cell with the attribute, cursor to 0,0 */

/* Print writes to the console and returns the number of characters. Formats: %d %u %x %c %s
 * %%, each with an optional '-' or '0' flag and a field width. aevum_print is the same call,
 * and aevum_vprint takes a va_list. */
int Print(const char *fmt, ...);
int aevum_print(const char *fmt, ...);
int aevum_vprint(const char *fmt, va_list ap);

/* aevum_vformat formats as aevum_vprint does, but hands the text to write in order, in pieces
 * of at most size characters, 1 to AEVUM_FORMAT_BUFFER. aevum_vprint is aevum_vformat with a
 * write that calls aevum_putc for each character and a size of 1, so it writes each character
 * as it is formatted. The kernel's Print writes larger pieces (spec/abi/kernel-v5.md). */
#define AEVUM_FORMAT_BUFFER 64
typedef void (*AevumFormatWrite)(const char *text, int len);
int aevum_vformat(AevumFormatWrite write, int size, const char *fmt, va_list ap);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
