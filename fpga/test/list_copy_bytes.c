// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../system/libgfx/internal.h"

static uint32_t source_words[8], target_words[8];

static bool copy_ok(uint32_t from, uint32_t to, uint32_t bytes)
{
    uint8_t *source = (uint8_t *)source_words;
    uint8_t *target = (uint8_t *)target_words;
    for (uint32_t i = 0; i < sizeof(source_words); i++) {
        source[i] = 0x30u + i;
        target[i] = 0xcc;
    }
    if (gfx_copy_bytes(target + to, source + from, bytes) != CONS32_DEVICE_OK) {
        return false;
    }
    for (uint32_t i = 0; i < sizeof(target_words); i++) {
        uint8_t expected = i >= to && i - to < bytes ? source[from + i - to] : 0xcc;
        if (target[i] != expected) {
            return false;
        }
    }
    return true;
}

int main(void)
{
    for (uint32_t from = 0; from < 4; from++) {
        for (uint32_t to = 0; to < 4; to++) {
            for (uint32_t bytes = 0; bytes <= 9; bytes++) {
                if (!copy_ok(4 + from, 4 + to, bytes)) {
                    return 1;
                }
            }
        }
    }
    return 0x600d;
}
