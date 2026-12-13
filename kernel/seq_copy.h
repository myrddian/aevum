// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CONS32_KERNEL_SEQ_COPY_H
#define CONS32_KERNEL_SEQ_COPY_H

#include "seq_abi.h"
#include <stdbool.h>

static inline bool seq_contains_bytes(uint32_t base, uint32_t size, uint32_t address, uint32_t bytes)
{
    return address >= base && bytes <= size && address - base <= size - bytes;
}

/* v12 permits a transfer within one aperture. Adjacent map and Copper banks are separate. */
static inline bool seq_copy_peer(const SeqConfig *config, uint32_t address, uint32_t bytes, uint32_t direction)
{
    static const uint32_t windows[][2] = {
        {0xf0000000u, 640u * 480u}, {0xf0100000u, 1024u * 768u},
        {0xf0200000u, 262144u}, {0xf0240000u, 32768u}, {0xf0248000u, 32768u},
        {0xf0250000u, 8192u}, {0xf0254000u, 8192u}, {0xf0256000u, 8192u},
        {0xf0258000u, 8192u}, {0xf025a000u, 8192u}, {0xf02a0000u, 49152u},
        {0xf02b0000u, 32768u}
    };

    if (seq_contains_bytes(config->scratch_base, config->scratch_bytes, address, bytes) ||
        (direction == 0 && seq_contains_bytes(0xf005e800u, 328u * 4u, address, bytes))) {
        return true;
    }
    for (uint32_t i = 0; i < sizeof(windows) / sizeof(windows[0]); i++) {
        if (seq_contains_bytes(windows[i][0], windows[i][1], address, bytes)) {
            return true;
        }
    }
    return false;
}

/* desc[0] is still a byte offset into the job's private data allocation. */
static inline bool seq_copy_admitted(const SeqConfig *config, const uint32_t *desc, bool graphics_v2)
{
    if ((config->authority & 3u) != SEQ_AUTH_GRAPHICS || desc[2] == 0 || desc[2] > 262144u ||
        desc[3] > 1 || ((desc[0] | desc[1]) & 3u) != 0) {
        return false;
    }
    uint32_t bytes = desc[2] * 4u;
    /* Kernel v9 K17 leaves V2 endpoint rejection to the device. */
    return seq_contains_bytes(0, config->data_bytes, desc[0], bytes) &&
           (graphics_v2 || seq_copy_peer(config, desc[1], bytes, desc[3]));
}

#endif
