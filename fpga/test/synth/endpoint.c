// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

/* Generate bus payloads and stereo references from the compact emulator. */
#include "sound_test.h"
#include <stdio.h>
#include <stdlib.h>

#define COMMAND (SOUND_BASE + 0x604u)

static void start_pcm(uint8_t *s)
{
    for (unsigned i = 0; i < 4; ++i) {
        set_word(s, SRAM_DATA, 0x08000800);
    }
    for (unsigned i = 0; i < 12; ++i) {
        set_word(s, CHANNEL(i) + 4, 7);
        set_word(s, CHANNEL(i) + 16, 65536);
        set_word(s, CHANNEL(i) + 20, 128);
        set_word(s, CHANNEL(i) + 28, 67);
    }
}

int main(void)
{
    uint32_t bytes = cons32_devices_bytes(CONS32_GRAPHICS_COMPACT, 65536, 16384, 32768, 16777216);
    uint8_t *s = calloc(bytes, 1);
    assert(s && cons32_devices_configure(s, bytes, CONS32_GRAPHICS_COMPACT,
                                          65536, 16384, 32768, 16777216) == bytes);
    cons32_devices_reset(s, CONS32_RAM_BYTES);
    uint32_t header[8];
    assert(fread(header, sizeof(uint32_t), 8, stdin) == 8);
    uint32_t words = header[5];
    unsigned frames = words == 1024 ? 128 : 11300;
    printf("%x %x %u %u\n", header[2], header[3], words, frames);
    set_word(s, COMMAND, 1);
    expect_frame(s, 0, 0);
    set_word(s, COMMAND, 2);
    set_word(s, SOUND_BASE + 0x610, header[3]);
    set_word(s, SOUND_BASE + 0x62c, header[2]);
    for (uint32_t i = 0; i < words; ++i) {
        uint32_t word;
        assert(fread(&word, sizeof(word), 1, stdin) == 1);
        set_word(s, SOUND_BASE + 0x614, word);
        printf("%x\n", word);
    }
    set_word(s, COMMAND, 3);
    expect_frame(s, 0, 0);
    start_pcm(s);
    next_frame(s);
    next_frame(s);
    set_word(s, COMMAND, 4);
    for (unsigned i = 0; i < frames; ++i) {
        if (i == 60) {
            set_word(s, SOUND_BASE + 0x618, 0x01001000);
            set_word(s, COMMAND, 5);
        }
        StereoFrame frame = next_frame(s);
        printf("%d %d\n", frame.left, frame.right);
    }
    expect_word(s, SOUND_BASE + 0x624, 0);
    free(s);
    return 0;
}
