/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "seq_internal.h"

#if __CONS32_PROFILE__
/* Software admission of a compact DMA list (ADR 0075). A compact bank checks no authority and
 * reaches every address, so before the kernel starts a job's list it checks every pair once,
 * against the job's registers as seq_bank.c keeps them. The list and descriptors are the
 * kernel's own copies, which the program cannot change, so one check holds for the whole run. */

#define OP_END 0u
#define OP_MOVE 1u
#define OP_COPY 3u
#define OP_SIGNAL 5u
#define OP_LOOP 6u
#define OP_JUMP 7u
#define MAX_PAIRS 8191u
#define MAX_DESCRIPTORS 256u
#define MAX_WORDS 524287u
#define FIXED_SOURCE 0x100u
#define FIXED_DESTINATION 0x200u
#define PP_CAPABILITIES ((const volatile uint32_t *)0xF005C370u)
#define PP_FIXED_ENDPOINTS 8u

typedef struct Window {
    uint32_t base, bytes;
} Window;

/* GRAPHICS COPY windows: both Copper banks, the frame slots, the frame list and the upload
 * window, whose every address pushes the next word. */
static const Window graphics_windows[] = {
    { 0xF0258000u, 0x4000u }, { 0xF0260000u, 0x4000u }, { 0xF0264000u, 0x1000u },
    { 0xF0270000u, 0x10000u },
};

/* GRAPHICS MOVE targets: Copper select, COMMIT, the PP job registers but the read-only token,
 * and the upload DEST, LENGTH and CONTROL. */
static const uint32_t graphics_moves[] = {
    0xF005C09Cu, 0xF005C30Cu, 0xF005C374u, 0xF005C37Cu, 0xF005C380u, 0xF005C384u,
    0xF005C340u, 0xF005C344u, 0xF005C348u,
};

static bool sound_move(uint32_t authority, uint32_t target)
{
    if (target == 0xF005B000u) {
        return true; /* the sample cursor */
    }
    if (target >= 0xF005B100u && target < 0xF005B100u + 12u * 0x40u) {
        uint32_t offset = (target - 0xF005B100u) & 0x3Fu; /* any PCM voice: the claim is exclusive */
        return (offset & 3u) == 0 && offset != 0x0Cu && offset != 0x20u;
    }
    if (target >= 0xF005B400u && target < 0xF005B400u + 8u * 0x40u) {
        uint32_t voice = (target - 0xF005B400u) / 0x40u;
        uint32_t offset = (target - 0xF005B400u) & 0x3Fu;
        return (authority & (0x100u << voice)) != 0 && (offset & 3u) == 0 && offset <= 0x1Cu;
    }
    return false;
}

static bool move_admitted(uint32_t authority, uint32_t target)
{
    uint32_t i;

    if ((authority & 3u) == SEQ_AUTH_SOUND) {
        return sound_move(authority, target);
    }
    if ((authority & 3u) == SEQ_AUTH_GRAPHICS) {
        for (i = 0; i < sizeof graphics_moves / sizeof graphics_moves[0]; i++) {
            if (graphics_moves[i] == target) {
                return true;
            }
        }
    }
    return false;
}

/* Whether the device side of a COPY, bytes from address, fixed or not, in direction (0 RAM to
 * device, 1 device to RAM), is an endpoint the authority may use. */
static bool endpoint_admitted(uint32_t authority, uint32_t address, uint32_t bytes, uint32_t direction,
                              bool fixed)
{
    uint32_t i;

    if ((authority & 3u) == SEQ_AUTH_SOUND) {
        return address == 0xF005B004u && fixed && direction == 0; /* the sample data port */
    }
    if ((authority & 3u) != SEQ_AUTH_GRAPHICS) {
        return false;
    }
    if (address == 0xF005C38Cu) {
        return fixed && direction == 1; /* the PP job data, popped once per word */
    }
    for (i = 0; i < sizeof graphics_windows / sizeof graphics_windows[0]; i++) {
        const Window *w = &graphics_windows[i];

        if (bytes <= w->bytes && address >= w->base && address - w->base <= w->bytes - bytes) {
            return true;
        }
    }
    return false;
}

static bool fixed_endpoints(void)
{
    uint32_t capabilities;

    return __builtin_mmio_read32(PP_CAPABILITIES, &capabilities) == 0 &&
           (capabilities & PP_FIXED_ENDPOINTS) != 0;
}

/* A COPY's descriptor: its RAM span lies wholly inside DATA, and its device span is an endpoint.
 * After the exchange that direction 1 makes, bit 8 holds the source and bit 9 the destination. */
static bool copy_admitted(const uint32_t *regs, const uint32_t *desc, uint32_t flags)
{
    uint32_t words = desc[2];
    uint32_t direction = desc[3];
    bool ram_fixed = (flags & (direction == 0 ? FIXED_SOURCE : FIXED_DESTINATION)) != 0;
    bool device_fixed = (flags & (direction == 0 ? FIXED_DESTINATION : FIXED_SOURCE)) != 0;
    uint32_t ram_bytes = ram_fixed ? 4u : words * 4u;
    uint32_t data = regs[SQ_DATA_BASE];

    if (words == 0 || words > MAX_WORDS || direction > 1 || ((desc[0] | desc[1]) & 3u) != 0 ||
        desc[0] < data || desc[0] - data > regs[SQ_DATA_BYTES] ||
        ram_bytes > regs[SQ_DATA_BYTES] - (desc[0] - data)) {
        return false;
    }
    return endpoint_admitted(regs[SQ_AUTHORITY], desc[1], device_fixed ? 4u : words * 4u, direction,
                             device_fixed);
}

static bool pair_admitted(const uint32_t *regs, const uint32_t *pair, uint32_t index, bool fixed)
{
    uint32_t argument = pair[0] & 0x0FFFFFFFu;
    uint32_t count = regs[SQ_LIST_COUNT];
    const uint32_t *descriptors = (const uint32_t *)regs[SQ_DESC_BASE];

    switch (pair[0] >> 28) {
    case OP_END:
        return argument == 0 && pair[1] == 0;
    case OP_MOVE:
        return move_admitted(regs[SQ_AUTHORITY], 0xF0000000u | argument);
    case OP_COPY:
        return argument < regs[SQ_DESC_COUNT] && (pair[1] & ~(FIXED_SOURCE | FIXED_DESTINATION)) == 0 &&
               (pair[1] == 0 || fixed) && copy_admitted(regs, descriptors + 4u * argument, pair[1]);
    case OP_SIGNAL:
        return argument < 16u && pair[1] == 0;
    case OP_LOOP:
        return (argument >> 16) == 0 && argument != 0 && pair[1] < index;
    case OP_JUMP:
        return argument == 0 && pair[1] < count;
    default:
        return false; /* WAIT, STREAM, PUBLISH and the sample batch are not on the compact banks */
    }
}

/* Whether the list in regs, the channel registers the kernel set, may start on a compact bank. */
bool seq_compact_admitted(const uint32_t *regs)
{
    const uint32_t *pairs = (const uint32_t *)regs[SQ_LIST_BASE];
    uint32_t count = regs[SQ_LIST_COUNT];
    bool fixed = fixed_endpoints();
    uint32_t i;

    if (count == 0 || count > MAX_PAIRS || regs[SQ_DESC_COUNT] > MAX_DESCRIPTORS ||
        pairs[2u * count - 2u] != 0 || pairs[2u * count - 1u] != 0) {
        return false;
    }
    for (i = 0; i < count; i++) {
        if (!pair_admitted(regs, pairs + 2u * i, i, fixed)) {
            return false;
        }
    }
    return true;
}
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
