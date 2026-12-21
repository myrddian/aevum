// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cons32_compact.h>
#include <cons32_snd.h>
#include <kernel.h>

/* Run with the 32 MiB board profile. The sound owner has exclusive use of
 * the sample port. Save and restore the probed words and its byte cursor. */
static int check_banks(void)
{
    uint32_t saved[32];
    uint32_t cursor = *CONS32_SOUND_SRAM_ADDR;
    int bad = 0;
    for (uint32_t i = 0; i < 32; i++) {
        uint32_t addr = (i >> 1) * 0x40000u + (i & 1u) * 0x3fffcu;
        *CONS32_SOUND_SRAM_ADDR = addr;
        saved[i] = *CONS32_SOUND_SRAM_DATA;
    }
    for (uint32_t i = 0; i < 32; i++) {
        uint32_t addr = (i >> 1) * 0x40000u + (i & 1u) * 0x3fffcu;
        *CONS32_SOUND_SRAM_ADDR = addr;
        *CONS32_SOUND_SRAM_DATA = 0xa5005a00u + i * 0x10001u;
        if (*CONS32_SOUND_SRAM_ADDR != ((addr + 4u) & 0x3fffffu)) bad = 1;
    }
    for (uint32_t i = 0; i < 32; i++) {
        uint32_t addr = (i >> 1) * 0x40000u + (i & 1u) * 0x3fffcu;
        *CONS32_SOUND_SRAM_ADDR = addr;
        if (*CONS32_SOUND_SRAM_DATA != 0xa5005a00u + i * 0x10001u) bad = 2;
        *CONS32_SOUND_SRAM_ADDR = addr;
        *CONS32_SOUND_SRAM_DATA = saved[i];
    }
    *CONS32_SOUND_SRAM_ADDR = cursor;
    return bad;
}

int main(void)
{
    uint32_t handle;
    uint32_t ram = *CONS32_RAM_SIZE;
    Print("CPU RAM %u MiB\n", ram >> 20);
    if (ram != 0x2000000u || snd_init() != CONS32_DEVICE_OK) return 3;
    int error = 4;
    if (snd_sample_begin(0x400000u, SND_SAMPLE_S16, &handle) == CONS32_DEVICE_OK &&
        snd_sample_free(handle) == CONS32_DEVICE_OK) {
        error = check_banks();
    }
    if (snd_shutdown() != CONS32_DEVICE_OK) return 5;
    if (!error) Print("PCM 4 MiB verified, 32 words and wrap OK\n");
    return error;
}
