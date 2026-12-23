/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The drawlist library on the host: the encoder and the software executor.
#include <stdio.h>
#include <string.h>

#include "../../../system/drawlist/drawlist.h"

#define W 64
#define H 48

static int failures;
static uint8_t pixels[W * H], page[W * H], font[256 * 16];
static uint32_t buffer[4096];

static void expect(bool ok, const char *name)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        failures++;
    }
}

static DlTarget target(void)
{
    return (DlTarget){pixels, W, H, page, font, NULL, NULL, 0, 0};
}

static void setup(DlList *l)
{
    for (int i = 0; i < W * H; i++) {
        pixels[i] = (uint8_t)(i * 7 + 3);
        page[i] = (uint8_t)(i * 13 + 5);
    }
    for (int c = 0; c < 256; c++) {
        for (int r = 0; r < 16; r++) {
            font[c * 16 + r] = (uint8_t)(c ^ r);
        }
    }
    *l = (DlList){buffer, 4096, 0};
}

static void fill_clipped(void)
{
    DlList l;
    uint8_t before[W * H];
    int32_t b[4];
    setup(&l);
    memcpy(before, pixels, sizeof pixels);
    dl_clip(&l, 10, 10, 20, 20);
    dl_fill(&l, 0, 0, 20, 20, 200);
    DlTarget t = target();
    expect(dl_check(&t, l.words, l.count) == 0, "fill check");
    expect(dl_run(&t, l.words, l.count, b) == 0, "fill run");
    bool ok = true;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            bool in = x >= 10 && x < 20 && y >= 10 && y < 20;
            ok = ok && pixels[y * W + x] == (in ? 200 : before[y * W + x]);
        }
    }
    expect(ok, "fill_clipped pixels");
    expect(b[0] == 10 && b[1] == 10 && b[2] == 10 && b[3] == 10, "fill_clipped bounds");
}

static void text_matches_reference(void)
{
    DlList l;
    uint8_t want[W * H];
    int32_t b[4];
    setup(&l);
    memcpy(want, pixels, sizeof pixels);
    const uint8_t chars[2] = {'A', 'b'}, styles[2] = {0, 1};
    const uint8_t fg[2] = {9, 40}, bg[2] = {2, 77};
    dl_style(&l, 0, fg[0], bg[0]);
    dl_style(&l, 1, fg[1], bg[1]);
    dl_text(&l, 5, 7, chars, styles, 2);
    for (int g = 0; g < 2; g++) {
        for (int r = 0; r < 16; r++) {
            for (int c = 0; c < 8; c++) {
                bool set = (font[chars[g] * 16 + r] >> (7 - c)) & 1;
                want[(7 + r) * W + 5 + g * 8 + c] = set ? fg[styles[g]] : bg[styles[g]];
            }
        }
    }
    DlTarget t = target();
    expect(dl_run(&t, l.words, l.count, b) == 0, "text run");
    expect(memcmp(want, pixels, sizeof pixels) == 0, "text_matches_reference");
    expect(b[0] == 5 && b[1] == 7 && b[2] == 16 && b[3] == 16, "text bounds");
}

static void text_clipped(void)
{
    DlList l;
    uint8_t before[W * H];
    int32_t b[4];
    setup(&l);
    memcpy(before, pixels, sizeof pixels);
    const uint8_t chars[1] = {'Q'}, styles[1] = {0};
    dl_style(&l, 0, 255, 1);
    dl_clip(&l, 0, 0, 10, 10);
    dl_text(&l, 4, 4, chars, styles, 1);
    DlTarget t = target();
    expect(dl_run(&t, l.words, l.count, b) == 0, "text_clipped run");
    bool ok = true;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            bool in = x >= 4 && x < 10 && y >= 4 && y < 10;
            bool set = (font['Q' * 16 + y - 4] >> (7 - (x - 4))) & 1;
            ok = ok && pixels[y * W + x] == (in ? (set ? 255 : 1) : before[y * W + x]);
        }
    }
    expect(ok, "text_clipped pixels");
}

static void copy_overlap(int dy, const char *name)
{
    DlList l;
    uint8_t want[W * H];
    int32_t b[4];
    setup(&l);
    int sy = dy > 0 ? 0 : 16;
    memcpy(want, pixels, sizeof pixels);
    if (dy > 0) {
        for (int r = 19; r >= 0; r--) {
            memmove(want + (sy + dy + r) * W + 8, want + (sy + r) * W + 4, 30);
        }
    } else {
        for (int r = 0; r < 20; r++) {
            memmove(want + (sy + dy + r) * W + 8, want + (sy + r) * W + 4, 30);
        }
    }
    dl_copy(&l, 4, sy, 30, 20, 8, sy + dy);
    DlTarget t = target();
    expect(dl_run(&t, l.words, l.count, b) == 0, name);
    expect(memcmp(want, pixels, sizeof pixels) == 0, name);
    expect(b[0] == 8 && b[1] == sy + dy && b[2] == 30 && b[3] == 20, "copy bounds");
}

static void pixels_and_keyed(void)
{
    DlList l;
    uint8_t before[W * H];
    int32_t b[4];
    setup(&l);
    memcpy(before, pixels, sizeof pixels);
    uint8_t key = page[2 * W + 3];
    dl_pixels(&l, 0, 0, 8, 4, -1);
    dl_pixels(&l, 0, 8, 8, 4, 0);
    l.words[l.count - 1] = key;
    DlTarget t = target();
    expect(dl_run(&t, l.words, l.count, b) == 0, "pixels run");
    bool ok = true;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 8; x++) {
            ok = ok && pixels[y * W + x] == page[y * W + x];
            uint8_t p = page[(y + 8) * W + x];
            ok = ok && pixels[(y + 8) * W + x] == (p == key ? before[(y + 8) * W + x] : p);
        }
    }
    expect(ok, "pixels_and_keyed");
    expect(b[0] == 0 && b[1] == 0 && b[2] == 8 && b[3] == 12, "pixels bounds");
}

static void malformed_one(uint32_t *words, int32_t count, const char *name)
{
    uint8_t before[W * H];
    int32_t b[4];
    memcpy(before, pixels, sizeof pixels);
    DlTarget t = target();
    expect(dl_check(&t, words, count) == DL_INVALID, name);
    expect(dl_run(&t, words, count, b) == DL_INVALID, name);
    expect(memcmp(before, pixels, sizeof pixels) == 0, name);
}

static void malformed_rejected(void)
{
    DlList l;
    setup(&l);
    dl_fill(&l, 0, 0, 8, 8, 1);
    uint32_t over[2 + 6];
    memcpy(over, l.words, 6 * 4);
    over[6] = 99u | 2u << 16;
    over[7] = 0;
    malformed_one(over, 8, "unknown op");
    uint32_t runs[6];
    memcpy(runs, l.words, 6 * 4);
    runs[0] = DL_FILL | 9u << 16;
    malformed_one(runs, 6, "count past list");
    DlList s = (DlList){buffer + 100, 100, 0};
    dl_fill(&s, 0, 0, 8, 8, 1);
    dl_style(&s, 16, 1, 2);
    malformed_one(s.words, s.count, "style 16 after a good fill");
}

static void encoder_full(void)
{
    DlList l;
    uint8_t chars[10000], styles[10000];
    uint32_t small[4096];
    memset(chars, 'x', sizeof chars);
    memset(styles, 0, sizeof styles);
    l = (DlList){small, 4096, 0};
    dl_fill(&l, 0, 0, 1, 1, 1);
    int32_t before = l.count;
    expect(!dl_text(&l, 0, 0, chars, styles, 10000), "encoder_full false");
    expect(l.count == before, "encoder_full count");
    int32_t last = l.count;
    l.capacity = last + 5;
    expect(!dl_fill(&l, 0, 0, 1, 1, 1) && l.count == last, "fill does not fit");
    expect(dl_clip(&l, 0, 0, 1, 1) && l.count == last + 5, "clip fits exactly");
}

/* A list that changes after it was checked: the drawing pass runs on mutated copies, on a target
 * with guard bytes on both sides, and nothing outside the target may change. */
static void changed_after_check(void)
{
    enum { GUARD = 64 };
    static uint8_t arena[GUARD + W * H + GUARD], pages[GUARD + W * H + GUARD];
    DlList l;
    int32_t b[4];
    setup(&l);
    memset(arena, 0xA5, sizeof arena);
    memset(pages, 0x5A, sizeof pages);
    const uint8_t chars[2] = {'a', 'b'}, styles[2] = {0, 1};
    dl_style(&l, 3, 5, 6);
    dl_text(&l, 0, 0, chars, styles, 2);
    dl_copy(&l, 0, 0, 8, 8, 20, 20);
    dl_fill(&l, 0, 0, 8, 8, 7);
    dl_pixels(&l, 0, 0, 8, 8, 9);
    expect(l.count == 4 + 5 + 7 + 6 + 6, "changed list shape");
    l.words[1] = 100;           /* STYLE k out of range */
    l.words[4 + 4] = 0x7f7f7f7fu; /* TEXT: both style bytes out of range */
    l.words[4 + 5 + 1] = (uint32_t)-100; /* COPY source outside the target */
    l.words[4 + 5 + 3] = 1000;
    l.words[4 + 5 + 7 + 5] = 0x1234u;    /* FILL index too wide */
    memcpy(arena + GUARD, pixels, W * H);
    memcpy(pages + GUARD, page, W * H);
    DlTarget t = {arena + GUARD, W, H, pages + GUARD, font, NULL, NULL, 0, 0};
    dl_draw(&t, l.words, l.count, b);
    bool ok = true;
    for (int i = 0; i < GUARD; i++) {
        ok = ok && arena[i] == 0xA5 && arena[GUARD + W * H + i] == 0xA5;
        ok = ok && pages[i] == 0x5A && pages[GUARD + W * H + i] == 0x5A;
    }
    expect(ok, "changed_after_check guards");
    expect(b[0] >= 0 && b[1] >= 0 && b[0] + b[2] <= W && b[1] + b[3] <= H, "changed_after_check bounds");
    uint32_t cut[2] = {DL_FILL | 6u << 16, 0};
    dl_draw(&t, cut, 2, b);
    expect(b[2] == 0, "list shorter than its header");
}

/* A small table in the smooth layout: glyph c row r at c * 64 + r * 4, pixel 2i in the low nibble. */
static uint8_t smooth[256 * 64];

static void smooth_set(int ch, int row, int col, int cover)
{
    uint8_t *b = &smooth[ch * 64 + row * 4 + col / 2];
    *b = (uint8_t)((col & 1) ? (*b & 0x0f) | (cover << 4) : (*b & 0xf0) | cover);
}

static void style_smooth_encodes(void)
{
    DlList l;
    setup(&l);
    expect(dl_style_font(&l, 5, 7, 9, true), "style_smooth ok");
    expect(l.count == 4 && l.words[0] == (3u | 4u << 16) && l.words[1] == (5u | 0x100u) &&
               l.words[2] == 7 && l.words[3] == 9,
           "style_smooth_encodes");
    l.count = 0;
    dl_style(&l, 5, 7, 9);
    expect(l.words[1] == 5, "dl_style is classic");
}

static void check_accepts_smooth(void)
{
    DlList l;
    setup(&l);
    DlTarget t = target();
    dl_style_font(&l, 5, 1, 2, true);
    expect(dl_check(&t, l.words, l.count) == 0, "check_accepts_smooth 0x105");
    l.words[1] = 0x205;
    expect(dl_check(&t, l.words, l.count) == DL_INVALID, "check refuses 0x205");
    l.words[1] = 16;
    expect(dl_check(&t, l.words, l.count) == DL_INVALID, "check refuses 16");
    l.words[1] = 0x110;
    expect(dl_check(&t, l.words, l.count) == DL_INVALID, "check refuses 0x110");
}

static void run_smooth_threshold(void)
{
    DlList l;
    int32_t b[4];
    setup(&l);
    memset(smooth, 0, sizeof smooth);
    smooth_set('A', 0, 0, 7);
    smooth_set('A', 0, 1, 8);
    smooth_set('A', 3, 6, 15);
    smooth_set('A', 3, 7, 1);
    const uint8_t chars[1] = {'A'}, styles[1] = {2};
    dl_style_font(&l, 2, 200, 100, true);
    dl_text(&l, 4, 6, chars, styles, 1);
    DlTarget t = target();
    t.smooth = smooth;
    expect(dl_run(&t, l.words, l.count, b) == 0, "smooth run");
    expect(pixels[6 * W + 4] == 100 && pixels[6 * W + 5] == 200, "run_smooth_threshold 7 and 8");
    expect(pixels[9 * W + 10] == 200 && pixels[9 * W + 11] == 100, "smooth 15 and 1");
    expect(pixels[10 * W + 4] == 100, "smooth empty is bg");
    /* The same glyph clipped draws the same pixels. */
    l.count = 0;
    dl_clip(&l, 0, 0, 6, 8);
    dl_style_font(&l, 2, 50, 60, true);
    dl_text(&l, 4, 6, chars, styles, 1);
    dl_run(&t, l.words, l.count, b);
    expect(pixels[6 * W + 4] == 60 && pixels[6 * W + 5] == 50, "smooth clipped");
}

static void run_smooth_null(void)
{
    DlList l;
    uint8_t want[W * H];
    int32_t b[4];
    setup(&l);
    const uint8_t chars[1] = {'Z'}, styles[1] = {1};
    dl_style(&l, 1, 30, 40);
    dl_text(&l, 8, 8, chars, styles, 1);
    DlTarget t = target();
    expect(dl_run(&t, l.words, l.count, b) == 0, "smooth_null classic run");
    memcpy(want, pixels, sizeof pixels);
    setup(&l);
    dl_style_font(&l, 1, 30, 40, true);
    dl_text(&l, 8, 8, chars, styles, 1);
    expect(dl_run(&t, l.words, l.count, b) == 0, "smooth_null run");
    expect(memcmp(want, pixels, sizeof pixels) == 0, "run_smooth_null");
}

int main(void)
{
    fill_clipped();
    text_matches_reference();
    text_clipped();
    copy_overlap(16, "copy_overlap_down");
    copy_overlap(-16, "copy_overlap_up");
    pixels_and_keyed();
    malformed_rejected();
    encoder_full();
    changed_after_check();
    style_smooth_encodes();
    check_accepts_smooth();
    run_smooth_threshold();
    run_smooth_null();
    if (failures == 0) {
        printf("drawlist tests passed\n");
    }
    return failures != 0;
}
