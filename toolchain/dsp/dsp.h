// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CONS32_DSP_HOST_H
#define CONS32_DSP_HOST_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { DSP_PROGRAM = 512, DSP_PARAMS = 256, DSP_TABLE = 8192, DSP_BUDGET = 1280 };

typedef enum { VOICE, CONTROL, FX, SECTION_COUNT } DspSection;

typedef struct {
    unsigned version, voices;
    uint32_t patch;
    unsigned length[SECTION_COUNT];
    uint32_t program[DSP_PROGRAM], param[DSP_PARAMS], table[DSP_TABLE];
    unsigned line[DSP_PROGRAM];
} DspImage;

static inline unsigned cons32_dsp_stride(unsigned voices)
{
    return voices <= 4 ? 64 : voices <= 8 ? 32 : voices <= 16 ? 16 : 8;
}

static inline unsigned cons32_dsp_words(const DspImage *image)
{
    return image->length[VOICE] + image->length[CONTROL] + image->length[FX];
}

static inline unsigned cons32_dsp_gaps(const DspImage *image)
{
    return (image->length[CONTROL] != 0) * 8u + (image->length[FX] != 0) * 8u;
}

static inline unsigned cons32_dsp_issues(const DspImage *image)
{
    return image->voices * image->length[VOICE] + image->length[CONTROL] + image->length[FX];
}

static inline unsigned cons32_dsp_code_limit(const DspImage *image)
{
    return image->version == 1 ? 256 : DSP_PROGRAM;
}

static inline unsigned cons32_dsp_table_limit(const DspImage *image)
{
    return image->version == 1 ? 512 : DSP_TABLE;
}

static inline DspSection cons32_dsp_part(const DspImage *image, unsigned pc)
{
    if (pc < image->length[VOICE]) {
        return VOICE;
    }
    return pc < image->length[VOICE] + image->length[CONTROL] ? CONTROL : FX;
}

bool cons32_dsp_integer(const char *s, int64_t min, int64_t max, uint32_t *out);
const char *cons32_dsp_encode(char **tokens, unsigned count, uint32_t *word);
void cons32_dsp_decode(FILE *out, uint32_t word);
bool cons32_dsp_validate(const DspImage *image);
bool cons32_dsp_assemble(FILE *in, DspImage *image);
void cons32_dsp_source(FILE *out, const DspImage *image);
void cons32_dsp_map(FILE *out, const DspImage *image);
void cons32_dsp_profile(const DspImage *image, bool schedule);
uint32_t cons32_dsp_shape(const DspImage *image);
bool cons32_dsp_read(FILE *in, DspImage *image);
bool cons32_dsp_write(FILE *out, const DspImage *image);

#endif
