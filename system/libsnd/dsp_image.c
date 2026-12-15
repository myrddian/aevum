// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
#include "internal.h"

/* Reflected CRC-32. The header's CRC field is absent from the stream. */
static const uint32_t nibble[16] = {
    0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
    0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
    0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
    0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu
};

static uint32_t checksum(const uint8_t *data, uint32_t bytes)
{
    uint32_t crc = 0xffffffffu;
    for (uint32_t i = 0; i < bytes; i++) {
        if (i == 28) {
            i = 32;
        }
        crc ^= data[i];
        crc = (crc >> 4) ^ nibble[crc & 15u];
        crc = (crc >> 4) ^ nibble[crc & 15u];
    }
    return ~crc;
}

uint32_t snd_dsp_stride(uint32_t shape)
{
    uint32_t voices = ((shape >> 8) & 31u) + 1;
    if (voices <= 8) {
        return voices == 4 ? 64u : 32u;
    }
    return voices <= 16 ? 16u : 8u;
}

/* Each mask names fields which must be zero. LIT has a 23-bit operand. */
static const uint32_t reserved[35] = {
    0x03ffffffu, 0, 0x007e0000u, 0x007e0000u, 0x038e0000u,
    0x0001ffffu, 0x0001ffffu, 0x0001ffffu, 0x0001ffffu, 0x000e0000u,
    0x000e0000u, 0x0381ffffu, 0x0001ffffu, 0x000fffffu, 0x0001ffffu,
    0x0381ffffu, 0x0381ffffu, 0x007fffffu, 0x000fffffu, 0,
    0x038fffffu, 0x038fffffu, 0x038fffffu, 0x007fffffu, 0x0001ffffu,
    0x0381ffffu, 0x0381ffffu, 0x007ffffeu, 0x03ffc000u, 0x03ffc000u,
    0x000efff0u, 0x007fffc0u, 0x007f8000u, 0x038f8000u, 0x007ffffeu
};

static bool instruction(uint32_t word, uint32_t limit, uint32_t section, uint32_t *width)
{
    uint32_t op = word >> 26;
    uint32_t k = word & 0x1ffffu;
    uint32_t params = section ? 256u : limit;

    if ((word & reserved[op]) != 0 ||
        ((reserved[op] & 0x03800000u) == 0 && (word & 0x03800000u) == 0)) {
        return false;
    }
    if ((op == 9 || op == 10) && k >= 24) {
        return false;
    }
    if ((op == 2 && k >= params) || ((op == 3 || op == 4) && k >= limit)) {
        return false;
    }
    if ((op == 28 || op == 29) && ((k & 63u) >= limit || (k >> 6) >= params)) {
        return false;
    }
    if (section == 1 && ((op >= 20 && op <= 22) || op == 31)) {
        return false;
    }
    if (op >= 32 && section != 2) {
        return false;
    }

    if (op == 15) {
        *width = 1;
    } else if (op == 25 || op == 28) {
        *width = 2;
    } else if (op == 16 || op == 17) {
        if (*width == 2) {
            return false;
        }
        if (op == 16) {
            *width = 1;
        }
    } else if (op == 26 || op == 27 || op == 29) {
        if (*width == 1) {
            return false;
        }
        if (op != 27) {
            *width = 2;
        }
    }
    return true;
}

static bool program(const uint32_t *code, uint32_t count, uint32_t section, uint32_t shape)
{
    uint32_t width[4];
    uint32_t limit = section ? 16u : snd_dsp_stride(shape);
    uint32_t last = shape >> 31 ? 34u : 24u;

    for (uint32_t i = 0; i < 4; i++) {
        width[i] = 0;
    }
    for (uint32_t pc = 0; pc < count; pc++) {
        uint32_t op = code[pc] >> 26;
        uint32_t lane = section ? pc & 3u : 0;
        if (op > last || !instruction(code[pc], limit, section, &width[lane])) {
            return false;
        }
        if (op == 33) {
            for (uint32_t j = 0; j < pc; j++) {
                if ((code[j] >> 26) == 33 && ((code[j] ^ code[pc]) & 32767u) == 0) {
                    return false;
                }
            }
        }
    }
    return true;
}

static bool payload(const uint32_t *code, uint32_t shape, bool ext)
{
    uint32_t capacity = ext ? 512u : 256u;
    uint32_t voices = ((shape >> 8) & 31u) + 1;
    uint32_t length = (shape & 255u) + 1;
    uint32_t ctrl = ((shape >> 16) & 255u) * 4;
    uint32_t fx = ((shape >> 24) & 127u) * 4;
    uint32_t words = length + ctrl + fx;
    uint32_t cost = voices * length + ctrl + fx + (ctrl ? 8 : 0) + (fx ? 8 : 0);
    uint32_t used = ctrl || fx ? 256u : voices * snd_dsp_stride(shape);

    if ((shape & 0xe000u) || (voices & 3u) || words > capacity || cost > 1280 ||
        (ext ? (shape >> 31) == 0 : (shape >> 16) != 0)) {
        return false;
    }
    if (!program(code, length, 0, shape) || !program(code+length, ctrl, 1, shape) ||
        !program(code+length+ctrl, fx, 2, shape)) {
        return false;
    }
    for (uint32_t i = words; i < capacity; i++) {
        if (code[i]) {
            return false;
        }
    }
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t value = code[capacity+i];
        if (value > 0xffffffu || (i >= used && value != 0)) {
            return false;
        }
    }
    for (uint32_t i = 0; i < (ext ? 8192u : 512u); i++) {
        uint32_t sample = code[capacity+256+i];
        if (sample > 32767u && sample < 0xffff8000u) {
            return false;
        }
    }
    return true;
}

Cons32DeviceStatus snd_dsp_validate(const void *file, uint32_t bytes)
{
    const uint32_t *h = file;
    bool ext = bytes == SND_DSP_V2_BYTES;

    if ((!ext && bytes != SND_DSP_V1_BYTES) || !snd_buffer(file, bytes, 4) ||
        h[0] != 0x44323343u || h[1] != (ext ? 0x00020002u : 0x00010001u) ||
        !h[2] || h[4] != 44100 || h[5] != (bytes - 32) / 4 || h[6] != 0 ||
        h[7] != checksum(file, bytes) || !payload(h+8, h[3], ext)) {
        return CONS32_DEVICE_INVALID;
    }
    return CONS32_DEVICE_OK;
}
