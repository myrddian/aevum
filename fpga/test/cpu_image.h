// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CONS32_FPGA_CPU_IMAGE_H
#define CONS32_FPGA_CPU_IMAGE_H
#include "sound_internal.h"
#include <stdio.h>
#include <string.h>

static int load_image(void *cpu, const char *path)
{
    uint8_t image[8 + 8 * CONS32_CONTROL_WORDS + 2 * CONS32_DISPATCH_WORDS];
    uint64_t control[CONS32_CONTROL_WORDS];
    uint16_t dispatch[CONS32_DISPATCH_WORDS];
    FILE *file = fopen(path, "rb");
    if (!file) {
        return 0;
    }
    int ok = fread(image, 1, sizeof(image), file) == sizeof(image) && fgetc(file) == EOF;
    fclose(file);
    if (!ok || memcmp(image, "C32U\3\0\0\0", 8)) {
        return 0;
    }
    for (unsigned i = 0; i < CONS32_CONTROL_WORDS; i++) {
        const uint8_t *word = image + 8 + 8 * i;
        control[i] = le_read(word) | ((uint64_t)le_read(word + 4) << 32);
    }
    for (unsigned i = 0; i < CONS32_DISPATCH_WORDS; i++) {
        const uint8_t *word = image + 8 + 8 * CONS32_CONTROL_WORDS + 2 * i;
        dispatch[i] = (uint16_t)(word[0] | (unsigned)word[1] << 8);
    }
    return cons32_cpu_load_program(cpu, control, dispatch);
}

#endif
