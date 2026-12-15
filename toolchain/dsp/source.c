// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dsp.h"
#include <ctype.h>
#include <inttypes.h>
#include <string.h>

typedef struct {
    DspSection section;
    bool seen_param[DSP_PARAMS], seen_wave[DSP_TABLE];
} Source;

enum { MAX_TOKENS = 5 };
static const char *const sections[] = {".VOICE", ".CONTROL", ".FX"};

static char *spaces(char *p)
{
    while (isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

// Require commas between operands. Adjacent commas must not discard a field.
static int split(char *line, char **tokens)
{
    line[strcspn(line, "#;")] = 0;
    char *p = spaces(line);
    int count = 0;
    while (*p) {
        if (count == MAX_TOKENS || *p == ',') {
            return -1;
        }
        tokens[count++] = p;
        while (*p && *p != ',' && !isspace((unsigned char)*p)) {
            *p = (char)toupper((unsigned char)*p);
            p++;
        }
        char *end = p;
        p = spaces(p);
        if (*p && count > 1) {
            if (*p != ',') {
                return -1;
            }
            p = spaces(p + 1);
            if (!*p) {
                return -1;
            }
        } else if (*p == ',') {
            return -1;
        }
        *end = 0;
    }
    return count;
}

static const char *initializer(DspImage *img, Source *src, char **t, int count, bool wave)
{
    uint32_t index, value;
    if (wave && !img->version) {
        return "declare .version before .wave";
    }
    unsigned limit = wave ? cons32_dsp_table_limit(img) : DSP_PARAMS;
    if (count != 3 || !cons32_dsp_integer(t[1], 0, limit - 1, &index)) {
        return "expected a valid absolute index and a value";
    }
    bool *seen = wave ? src->seen_wave : src->seen_param;
    if (seen[index]) {
        return "duplicate initializer";
    }
    seen[index] = true;
    if (wave) {
        if (!cons32_dsp_integer(t[2], -32768, 32767, &value)) {
            return "table sample must fit signed 16 bits";
        }
        img->table[index] = value;
    } else {
        if (!cons32_dsp_integer(t[2], -8388608, 16777215, &value)) {
            return "parameter must fit 24 bits";
        }
        img->param[index] = value & 0xffffff;
    }
    return NULL;
}

static const char *directive(DspImage *img, Source *src, char **t, int count)
{
    for (unsigned i = 0; i < SECTION_COUNT; ++i) {
        if (strcmp(t[0], sections[i]) != 0) {
            continue;
        }
        if (count != 1 || (!i && src->section != SECTION_COUNT) ||
            (i && (src->section >= i || !img->length[src->section]))) {
            return "expected nonempty sections in .voice, .control, .fx order";
        }
        src->section = (DspSection)i;
        return NULL;
    }
    if (src->section != SECTION_COUNT) {
        return "unknown directive or metadata after code";
    }
    if (strcmp(t[0], ".PARAM") == 0 || strcmp(t[0], ".WAVE") == 0) {
        return initializer(img, src, t, count, t[0][1] == 'W');
    }
    uint32_t value;
    if (count != 2 || !cons32_dsp_integer(t[1], 1, UINT32_MAX, &value)) {
        return "expected one nonzero unsigned value";
    }
    if (strcmp(t[0], ".VERSION") == 0 && !img->version && value <= 2) {
        img->version = value;
    } else if (strcmp(t[0], ".PATCH") == 0 && !img->patch) {
        img->patch = value;
    } else if (strcmp(t[0], ".VOICES") == 0 && !img->voices) {
        img->voices = value;
    } else {
        return "unknown, invalid or repeated directive";
    }
    return NULL;
}

static const char *parse_line(DspImage *img, Source *src, unsigned lineno, char *line)
{
    char *tokens[MAX_TOKENS];
    int count = split(line, tokens);
    if (count == 0) {
        return NULL;
    }
    if (count < 0) {
        return "expected comma-separated operands";
    }
    if (*tokens[0] == '.') {
        return directive(img, src, tokens, count);
    }
    if (src->section == SECTION_COUNT) {
        return "expected .voice before the first instruction";
    }
    unsigned pc = cons32_dsp_words(img);
    if (pc >= DSP_PROGRAM) {
        return "program exceeds 512 words";
    }
    img->line[pc] = lineno;
    img->length[src->section]++;
    return cons32_dsp_encode(tokens, (unsigned)count, &img->program[pc]);
}

bool cons32_dsp_assemble(FILE *in, DspImage *img)
{
    Source src = {.section = SECTION_COUNT};
    char line[1024];
    unsigned n = 0, lineno = 1;
    for (;;) {
        int c = fgetc(in);
        if (c == 0 || (n == sizeof line - 1 && c != EOF && c != '\n')) {
            fprintf(stderr, "line %u: NUL byte or line exceeds 1023 bytes\n", lineno);
            return false;
        }
        if (c != EOF && c != '\n') {
            line[n++] = (char)c;
            continue;
        }
        line[n] = 0;
        const char *error = parse_line(img, &src, lineno, line);
        if (error) {
            fprintf(stderr, "line %u: %s\n", lineno, error);
            return false;
        }
        if (c == EOF) {
            break;
        }
        lineno++;
        n = 0;
    }
    if (ferror(in) || src.section == SECTION_COUNT || !img->length[src.section]) {
        fprintf(stderr, "cons32-dsp: unreadable source or empty program section\n");
        return false;
    }
    return cons32_dsp_validate(img);
}

void cons32_dsp_source(FILE *out, const DspImage *img)
{
    fprintf(out, ".version %u\n.patch 0x%08" PRIx32 "\n.voices %u\n", img->version,
            img->patch, img->voices);
    for (unsigned i = 0; i < DSP_PARAMS; i++) {
        if (img->param[i]) {
            fprintf(out, ".param %u, 0x%06" PRIx32 "\n", i, img->param[i]);
        }
    }
    for (unsigned i = 0; i < cons32_dsp_table_limit(img); i++) {
        if (img->table[i]) {
            int32_t value = (int32_t)(img->table[i] & 0xffff);
            fprintf(out, ".wave %u, %" PRId32 "\n", i, value >= 32768 ? value - 65536 : value);
        }
    }
    unsigned pc = 0;
    for (unsigned s = 0; s < SECTION_COUNT; s++) {
        if (img->length[s]) {
            fprintf(out, "\n%s\n", sections[s]);
        }
        for (unsigned i = 0; i < img->length[s]; i++) {
            fputs("    ", out);
            cons32_dsp_decode(out, img->program[pc++]);
            fputc('\n', out);
        }
    }
}

void cons32_dsp_map(FILE *out, const DspImage *img)
{
    fputs("pc\tfile_byte\tline\tsection\tword\tinstruction\n", out);
    for (unsigned pc = 0; pc < cons32_dsp_words(img); pc++) {
        fprintf(out, "%u\t%u\t%u\t%s\t%08" PRIx32 "\t", pc, 32 + 4 * pc, img->line[pc],
                sections[cons32_dsp_part(img, pc)] + 1, img->program[pc]);
        cons32_dsp_decode(out, img->program[pc]);
        fputc('\n', out);
    }
}
