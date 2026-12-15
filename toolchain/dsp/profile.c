// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dsp.h"
#include <inttypes.h>

enum { FIRST_ISSUE = 80 };

static void slot(const DspImage *img, unsigned clock, const char *section, unsigned voice,
                 unsigned pc)
{
    printf("%4u  %-7s %2u %3u  ", clock, section, voice, pc);
    cons32_dsp_decode(stdout, img->program[pc]);
    putchar('\n');
}

static void schedule(const DspImage *img)
{
    unsigned body = img->length[VOICE];
    unsigned ctrl = img->length[CONTROL];
    unsigned clock = FIRST_ISSUE;
    puts("tick  section id  pc  instruction");
    for (unsigned i = 0; i < ctrl; ++i) {
        slot(img, clock++, "control", i % 4, body + i);
    }
    if (ctrl) {
        printf("%4u  handoff 8 clocks\n", clock);
        clock += 8;
    }
    for (unsigned group = 0; group < img->voices; group += 4) {
        for (unsigned pc = 0; pc < body; ++pc) {
            for (unsigned lane = 0; lane < 4; ++lane) {
                slot(img, clock++, "voice", group + lane, pc);
            }
        }
    }
    if (img->length[FX]) {
        printf("%4u  handoff 8 clocks\n", clock);
        clock += 8;
    }
    for (unsigned i = 0; i < img->length[FX]; ++i) {
        slot(img, clock++, "fx", i % 4, body + ctrl + i);
    }
}

void cons32_dsp_profile(const DspImage *img, bool detail)
{
    unsigned body = img->length[VOICE];
    unsigned ctrl = img->length[CONTROL];
    unsigned effects = img->length[FX];
    unsigned issues = cons32_dsp_issues(img);
    unsigned gaps = cons32_dsp_gaps(img);
    unsigned used = issues + gaps;
    unsigned first = FIRST_ISSUE + ctrl + (ctrl ? 8 : 0);
    unsigned ceiling = (DSP_BUDGET - gaps - ctrl - effects) / body;
    ceiling = ceiling > 32 ? 32 : ceiling - ceiling % 4;

    printf("revision %u  patch 0x%08" PRIx32 "  shape 0x%08" PRIx32 "\n",
           img->version, img->patch, cons32_dsp_shape(img));
    printf("voices %u  body %u  control %u  fx %u  stride %u\n",
           img->voices, body, ctrl, effects, cons32_dsp_stride(img->voices));
    printf("issues %u  high-water %u  handoff %u  clocks %u/%u  unused %u\n", issues,
           issues, gaps, used, DSP_BUDGET, DSP_BUDGET - used);
    printf("prime %u ticks  timing-only voice ceiling %u\n", effects ? 24 : 1, ceiling);
    puts("voice  first  last  step");
    for (unsigned v = 0; v < img->voices; v++) {
        unsigned start = first + (v / 4) * 4 * body + v % 4;
        printf("%5u  %5u  %4u  4\n", v, start, start + 4 * (body - 1));
    }
    if (detail) {
        schedule(img);
    }
}
