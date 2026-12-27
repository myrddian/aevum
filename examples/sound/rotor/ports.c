// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rotor.h"

/* Every direct access to the PCM voices. In user mode each access traps to the
 * kernel, so neighbouring registers go in one block move, which traps once. */
#define CHUNK 4096u

static uint32_t chunk[CHUNK / 4];

void port_write(uint32_t port, uint32_t value)
{
    *(__device uint32_t *)port = value;
}

void port_burst(uint32_t port, const uint32_t *words, uint32_t count)
{
    (void)__builtin_movew((volatile uint32_t *)port, words, count);
}

AevumDeviceStatus port_load(const char *bank, uint32_t *directory)
{
    int32_t size = FileSize(bank);
    if (size < 128 || (size & 3)) {
        return AEVUM_DEVICE_INVALID;
    }
    *AEVUM_SOUND_SRAM_ADDR = 0;
    for (uint32_t offset = 0; offset < (uint32_t)size; offset += CHUNK) {
        uint32_t bytes = (uint32_t)size - offset;
        bytes = bytes > CHUNK ? CHUNK : bytes;
        if (FileReadAt(bank, (uint8_t *)chunk, bytes, offset) != size) {
            return AEVUM_DEVICE_IO;
        }
        if (offset == 0) {
            memcpy(directory, chunk, SAMPLES * 2 * sizeof(uint32_t));
        }
        if (__builtin_outw(AEVUM_SOUND_SRAM_DATA, chunk, bytes / 4)) {
            return AEVUM_DEVICE_REFUSED;
        }
    }
    return AEVUM_DEVICE_OK;
}
