// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dsp.h"
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    const char *fields;
} Op;

// One table for source operands, the canonical encoding and disassembly.
static const Op ops[] = {
    {"NOP", ""},      {"LIT", "dl"},    {"PARAM", "dk"},  {"LOAD", "dk"},
    {"STORE", "xk"},  {"ADD", "dxy"},   {"SUB", "dxy"},   {"AND", "dxy"},
    {"XOR", "dxy"},   {"SHL", "dxk"},   {"ASR", "dxk"},   {"LT", "xy"},
    {"SEL", "dxy"},   {"CLIP", "dx"},   {"MUL", "dxy"},   {"SETACC", "xy"},
    {"MAC", "xy"},    {"GETACC", "d"},  {"TABLE", "dx"},  {"RAMP", "dxyk"},
    {"LEFT", "x"},    {"RIGHT", "x"},   {"SEND", "x"},    {"VOICE", "d"},
    {"OR", "dxy"},    {"WSET", "xy"},   {"WMAC", "xy"},   {"WGET", "dk"},
    {"FSET", "k"},    {"FMAC", "k"},    {"WAVE", "dxk"},  {"CONTROL", "dk"},
    {"DREAD", "dk"},  {"DWRITE", "xk"}, {"INPUT", "dk"}
};
enum { OP_COUNT = sizeof ops / sizeof ops[0] };

bool cons32_dsp_integer(const char *s, int64_t min, int64_t max, uint32_t *out)
{
    const char *digits = s + (*s == '-' || *s == '+');
    int base = digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X') ? 16 : 10;
    char *end;
    errno = 0;
    intmax_t value = strtoimax(s, &end, base);
    if (errno || end == s || *end || value < min || value > max) {
        return false;
    }
    *out = (uint32_t)value;
    return true;
}

static unsigned shift(char field)
{
    return field == 'd' ? 23 : field == 'x' ? 20 : field == 'y' ? 17 : 0;
}

static uint32_t mask(char field)
{
    return field == 'l' ? 0x7fffff : field == 'k' ? 0x1ffff : 7;
}

const char *cons32_dsp_encode(char **tokens, unsigned count, uint32_t *word)
{
    unsigned code = 0;
    while (code < OP_COUNT && strcmp(tokens[0], ops[code].name) != 0) {
        code++;
    }
    if (code == OP_COUNT) {
        return "unknown DSP mnemonic";
    }
    const char *fields = ops[code].fields;
    if (strlen(fields) + 1 != count) {
        return "wrong operand count";
    }
    *word = code << 26;
    for (unsigned i = 0; fields[i]; i++) {
        char field = fields[i];
        const char *text = tokens[i + 1];
        uint32_t value;
        if (field == 'l') {
            if (!cons32_dsp_integer(text, -4194304, 4194303, &value)) {
                return "expected signed 23-bit literal";
            }
        } else if (field == 'k') {
            if (!cons32_dsp_integer(text, 0, 131071, &value)) {
                return "expected unsigned 17-bit immediate";
            }
        } else {
            if (text[0] != 'R' || text[1] < '0' || text[1] > '7' || text[2]) {
                return "expected R0 through R7";
            }
            value = (uint32_t)(text[1] - '0');
        }
        *word |= (value & mask(field)) << shift(field);
    }
    return NULL;
}

void cons32_dsp_decode(FILE *out, uint32_t word)
{
    Op op = ops[word >> 26];
    fputs(op.name, out);
    for (unsigned i = 0; op.fields[i]; i++) {
        char field = op.fields[i];
        uint32_t value = (word >> shift(field)) & mask(field);
        fputs(i == 0 ? " " : ", ", out);
        if (field == 'l') {
            int32_t lit = (int32_t)value - (value >= 0x400000 ? 0x800000 : 0);
            fprintf(out, "%" PRId32, lit);
        } else if (field == 'k') {
            fprintf(out, "%" PRIu32, value);
        } else {
            fprintf(out, "R%" PRIu32, value);
        }
    }
}

static const char *check_operands(const DspImage *img, unsigned pc)
{
    unsigned w = img->program[pc], code = w >> 26, k = w & 0x1ffff;
    DspSection section = cons32_dsp_part(img, pc);
    if (code >= OP_COUNT || (img->version == 1 && code > 24)) {
        return "opcode unavailable in this revision";
    }
    uint32_t allowed = 0xfc000000u;
    for (const char *f = ops[code].fields; *f; f++) {
        if (*f == 'd' && !(w & (7u << 23))) {
            return "R0 cannot be a destination";
        }
        allowed |= mask(*f) << shift(*f);
    }
    if (w & ~allowed) {
        return "reserved instruction bits set";
    }
    if (section == CONTROL && ((code >= 20 && code <= 22) || code == 31)) {
        return "control section cannot read CONTROL or mix audio";
    }
    if (code >= 32 && section != FX) {
        return "delay and INPUT operations require the FX section";
    }
    unsigned stride = cons32_dsp_stride(img->voices);
    unsigned states = section == VOICE ? stride : 16;
    unsigned params = section == VOICE ? stride : 256;
    if (code == 2 && k >= params) {
        return "parameter outside record";
    }
    if ((code == 3 || code == 4) && k >= states) {
        return "state outside record";
    }
    if ((code == 28 || code == 29) && ((k & 63) >= states || (k >> 6) >= params)) {
        return "fused tap outside state or parameter record";
    }
    if (((code == 9 || code == 10) && k > 23) || ((code == 27 || code == 34) && k > 1) ||
        (code == 30 && k > 15) || (code == 31 && k > 63) ||
        ((code == 32 || code == 33) && k > 32767)) {
        return "immediate outside instruction range";
    }
    return NULL;
}

// In global streams each lane has a separate accumulator. The voice body
// executes unchanged for each context, so checking one copy suffices.
static const char *check_history(const DspImage *img, unsigned pc, unsigned *width)
{
    unsigned w = img->program[pc], code = w >> 26;
    if (code == 33) {
        for (unsigned i = 0; i < pc; ++i) {
            if ((img->program[i] >> 26) == 33 && ((img->program[i] ^ w) & 32767) == 0) {
                return "duplicate DWRITE to the same offset";
            }
        }
    }
    unsigned next = 0;
    if (code >= 15 && code <= 17) {
        next = 40;
    }
    if (code >= 25 && code <= 29) {
        next = 56;
    }
    if (next) {
        bool start = code == 15 || code == 25 || code == 28;
        if (!start && *width && *width != next) {
            return "start a new accumulation before switching widths";
        }
        if (code != 17 && code != 27) {
            *width = next;
        }
    }
    return NULL;
}

static bool reject(const char *message)
{
    fprintf(stderr, "cons32-dsp: %s\n", message);
    return false;
}

static bool check_layout(const DspImage *img)
{
    if ((img->version != 1 && img->version != 2) || !img->patch) {
        return reject("expected revision 1 or 2 and a nonzero patch ID");
    }
    if (img->voices < 4 || img->voices > 32 || img->voices % 4) {
        return reject("voice count must be a multiple of four from 4 to 32");
    }
    if (img->length[VOICE] < 1 || img->length[VOICE] > 256) {
        return reject("expected 1 to 256 voice instructions");
    }
    if (img->length[CONTROL] % 4 || img->length[FX] % 4) {
        return reject("control and FX lengths must be multiples of four");
    }
    if (img->version == 1 && cons32_dsp_gaps(img)) {
        return reject("global sections require revision 2");
    }
    if (cons32_dsp_words(img) > cons32_dsp_code_limit(img)) {
        return reject("program exceeds instruction memory");
    }
    if (cons32_dsp_issues(img) + cons32_dsp_gaps(img) > DSP_BUDGET) {
        return reject("issue and handoff cost exceeds 1280 clocks");
    }
    return true;
}

bool cons32_dsp_validate(const DspImage *img)
{
    if (!check_layout(img)) {
        return false;
    }
    unsigned width[SECTION_COUNT][4] = {{0}};
    for (unsigned pc = 0; pc < cons32_dsp_words(img); pc++) {
        DspSection section = cons32_dsp_part(img, pc);
        unsigned lane = section == VOICE ? 0 : (pc - img->length[VOICE]) % 4;
        const char *error = check_operands(img, pc);
        if (!error) {
            error = check_history(img, pc, &width[section][lane]);
        }
        if (error) {
            if (img->line[pc]) {
                fprintf(stderr, "line %u, ", img->line[pc]);
            }
            fprintf(stderr, "PC %u: %s\n", pc, error);
            return false;
        }
    }
    for (unsigned i = cons32_dsp_words(img); i < DSP_PROGRAM; i++) {
        if (img->program[i]) {
            return reject("nonzero program padding");
        }
    }
    unsigned used = cons32_dsp_gaps(img) ? DSP_PARAMS : img->voices * cons32_dsp_stride(img->voices);
    for (unsigned i = 0; i < DSP_PARAMS; i++) {
        if (img->param[i] > 0xffffff || (i >= used && img->param[i])) {
            return reject("noncanonical or unused parameter word");
        }
    }
    for (unsigned i = 0; i < DSP_TABLE; i++) {
        uint32_t word = img->table[i];
        if ((word > 32767 && word < 0xffff8000u) ||
            (i >= cons32_dsp_table_limit(img) && word)) {
            return reject("noncanonical or unused table entry");
        }
    }
    return true;
}
