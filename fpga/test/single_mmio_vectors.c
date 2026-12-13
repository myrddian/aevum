// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "list_internal.h"

#include <stdio.h>

static ListEngine engine;
static const ListDeviceView view = {.ram_bytes = 1u << 24};

static void access_word(unsigned cmd, unsigned offset, unsigned value, unsigned lanes)
{
    unsigned address = LIST_CONTROL_BASE + 0x100 + offset;
    uint64_t result = list_control_access(&engine, NULL, &view, cmd, address, value, lanes,
                                          CONS32_BUS_PROFILE_V5_1);
    printf("%x %x %x %x %x %x %x %x\n", cmd, address, value, lanes, (uint32_t)result,
           !!(result & CONS32_BUS_READY), !!(result & CONS32_BUS_ERROR),
           (unsigned)(result >> CONS32_BUS_REFUSAL_SHIFT));
}

int main(void)
{
    const unsigned read = CONS32_BUS_READ;
    const unsigned write = CONS32_BUS_WRITE;
    const unsigned regs[] = {0, 4, 8, 12, 0x24, 0x28, 0x30, 0x34, 0x38, 0x3c, 0x40};
    for (unsigned i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
        access_word(read, regs[i], 0, 15);
    }
    access_word(write, 0, 0x104, 15);
    access_word(write, 4, 3, 15);
    access_word(write, 0x24, 1, 15);
    access_word(read, 0x28, 0, 15);

    access_word(write, 0, 0x204, 15);
    access_word(read, 0, 0, 15);
    access_word(write, 0x24, 1, 15);
    access_word(write, 0x24, 2, 15);
    access_word(read, 0x28, 0, 15);
    access_word(read, 0x30, 0, 15);
    access_word(write, 0x34, 1u << 18, 15);
    access_word(read, 0x30, 0, 15);
    access_word(write, 0x30, 1, 15);
    access_word(write, 0x24, 7, 15);
    access_word(read, 0x28, 0, 5);
    access_word(write, 4, 12, 7);
    access_word(read, 4, 0, 15);
    access_word(read, 0x28, 0, 0);
    access_word(read, 0x29, 0, 15);
    access_word(read, 0x54, 0, 15);
    access_word(write, 0x38, 1, 15);
    access_word(write, 0x24, 1, 15);

    return ferror(stdout);
}
