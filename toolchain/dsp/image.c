// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dsp.h"

enum { HEADER = 32, MAX_FILE = HEADER + 4 * (DSP_PROGRAM + DSP_PARAMS + DSP_TABLE) };

static unsigned payload(const DspImage *img)
{
    return cons32_dsp_code_limit(img) + DSP_PARAMS + cons32_dsp_table_limit(img);
}

static uint32_t get_word(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put_word(unsigned char *p, uint32_t word)
{
    for (unsigned i = 0; i < 4; i++) {
        p[i] = (unsigned char)(word >> (8 * i));
    }
}

static uint32_t checksum(const unsigned char *bytes, size_t n)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < n; i++) {
        if (i >= 28 && i < HEADER) {
            continue;
        }
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0);
        }
    }
    return crc ^ UINT32_MAX;
}

uint32_t cons32_dsp_shape(const DspImage *img)
{
    uint32_t shape = (img->voices - 1) << 8 | (img->length[VOICE] - 1);
    if (img->version == 2) {
        shape |= 0x80000000u | (img->length[CONTROL] / 4u) << 16 | (img->length[FX] / 4u) << 24;
    }
    return shape;
}

static bool header_error(const char *message)
{
    fprintf(stderr, "cons32-dsp: invalid C32D image (%s)\n", message);
    return false;
}

bool cons32_dsp_read(FILE *in, DspImage *img)
{
    unsigned char bytes[MAX_FILE + 1];
    size_t n = fread(bytes, 1, sizeof bytes, in);
    if (ferror(in)) {
        return header_error("read error");
    }
    if (n < HEADER || get_word(bytes) != 0x44323343u) {
        return header_error("header or magic");
    }
    img->version = get_word(bytes + 4) & 0xffff;
    if ((img->version != 1 && img->version != 2) || get_word(bytes + 4) >> 16 != img->version) {
        return header_error("version");
    }
    if (n != HEADER + 4 * payload(img) || get_word(bytes + 20) != payload(img)) {
        return header_error("length or word count");
    }
    if (get_word(bytes + 16) != 44100 || get_word(bytes + 24)) {
        return header_error("sample rate or reserved field");
    }
    if (get_word(bytes + 28) != checksum(bytes, n)) {
        return header_error("CRC mismatch");
    }
    img->patch = get_word(bytes + 8);
    uint32_t shape = get_word(bytes + 12);
    img->voices = 1 + ((shape >> 8) & 31);
    img->length[VOICE] = 1 + (shape & 255);
    img->length[CONTROL] = 4 * ((shape >> 16) & 255);
    img->length[FX] = 4 * ((shape >> 24) & 127);
    if (cons32_dsp_shape(img) != shape) {
        return header_error("SHAPE version or reserved bits");
    }
    const unsigned char *p = bytes + HEADER;
    for (unsigned i = 0; i < cons32_dsp_code_limit(img); i++, p += 4) {
        img->program[i] = get_word(p);
    }
    for (unsigned i = 0; i < DSP_PARAMS; i++, p += 4) {
        img->param[i] = get_word(p);
    }
    for (unsigned i = 0; i < cons32_dsp_table_limit(img); i++, p += 4) {
        img->table[i] = get_word(p);
    }
    return cons32_dsp_validate(img);
}

bool cons32_dsp_write(FILE *out, const DspImage *img)
{
    unsigned char bytes[MAX_FILE];
    put_word(bytes, 0x44323343u);
    put_word(bytes + 4, img->version * 0x10001u);
    put_word(bytes + 8, img->patch);
    put_word(bytes + 12, cons32_dsp_shape(img));
    put_word(bytes + 16, 44100);
    put_word(bytes + 20, payload(img));
    put_word(bytes + 24, 0);
    unsigned char *p = bytes + HEADER;
    for (unsigned i = 0; i < cons32_dsp_code_limit(img); i++, p += 4) {
        put_word(p, img->program[i]);
    }
    for (unsigned i = 0; i < DSP_PARAMS; i++, p += 4) {
        put_word(p, img->param[i]);
    }
    for (unsigned i = 0; i < cons32_dsp_table_limit(img); i++, p += 4) {
        put_word(p, img->table[i]);
    }
    size_t n = (size_t)(p - bytes);
    put_word(bytes + 28, checksum(bytes, n));
    return fwrite(bytes, 1, n, out) == n;
}
