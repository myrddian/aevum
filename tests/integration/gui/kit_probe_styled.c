/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "../../../system/drawlist/drawlist.h"
#include "../../../system/libgui/protocol.h"
#include "kit.h"
#include "kit_probe.h"

/* kit_text_styled and the console colour map, on an in-memory canvas with no desktop. */

#define W 160
#define H 32
#define LIST_WORDS 1024

static struct KitTheme theme;
static uint8_t pixels[W * H];

/* What a walk over a list found: the last style set into each slot and what each TEXT named. */
typedef struct {
    uint32_t fg[DL_STYLES], bg[DL_STYLES], flags[DL_STYLES];
    int32_t texts;
    int32_t bad;       /* TEXTs whose slot had no STYLE matching the pair that was due */
    int32_t smooth;    /* STYLEs that carried the smooth bit */
} Walk;

/* Walks list; the TEXT number n must name a slot whose style is fg = n and bg = n + 20, smooth as
 * given by smooth_of(n). */
static Walk walk(const DlList *list, bool smooth_all)
{
    Walk w;
    memset(&w, 0, sizeof w);
    for (int32_t at = 0; at < list->count;) {
        uint32_t head = list->words[at];
        uint32_t op = head & 0xffffu;
        int32_t len = (int32_t)(head >> 16);
        const uint32_t *c = list->words + at;
        if (op == DL_STYLE) {
            uint32_t k = c[1] & 0xffu;
            w.fg[k] = c[2];
            w.bg[k] = c[3];
            w.flags[k] = c[1] & DL_STYLE_SMOOTH;
            w.smooth += (c[1] & DL_STYLE_SMOOTH) ? 1 : 0;
        } else if (op == DL_TEXT) {
            uint32_t slot = (c[4] >> 8) & 0xffu;
            bool want = smooth_all ? w.flags[slot] != 0 : w.flags[slot] == 0;
            if (slot >= DL_STYLES || w.fg[slot] != (uint32_t)w.texts || w.bg[slot] != (uint32_t)w.texts + 20u ||
                !want) {
                w.bad++;
            }
            w.texts++;
        }
        at += len > 0 ? len : list->count;
    }
    return w;
}

static void record_styled_smooth(void)
{
    uint32_t words[LIST_WORDS];
    DlList list = {words, LIST_WORDS, 0};
    KitCanvas c = {pixels, W, H, {0, 0, W, H}, &theme, 0, &list, false};
    uint32_t style_at = 0;
    bool ok;

    kit_text_styled(&c, 8, 4, "Hi", 2, 7, 9, true);
    /* A clip comes first, then STYLE with the bit and the palette indices, then TEXT. */
    while (style_at < (uint32_t)list.count && (words[style_at] & 0xffffu) != DL_STYLE) {
        style_at += words[style_at] >> 16;
    }
    ok = style_at < (uint32_t)list.count && (words[style_at + 1] & DL_STYLE_SMOOTH) &&
         words[style_at + 2] == 7 && words[style_at + 3] == 9;
    if (ok) {
        uint32_t text_at = style_at + (words[style_at] >> 16);
        ok = (words[text_at] & 0xffffu) == DL_TEXT && words[text_at + 3] == 2 &&
             ((words[text_at + 4] >> 8) & 0xffu) == (words[style_at + 1] & 0xffu);
    }
    report("record_styled_smooth", ok && !c.overflow, "no STYLE with the smooth bit and the colours, then TEXT");
}

static void record_styled_slots(void)
{
    uint32_t words[LIST_WORDS];
    DlList list = {words, LIST_WORDS, 0};
    KitCanvas c = {pixels, W, H, {0, 0, W, H}, &theme, 0, &list, false};

    for (int32_t i = 0; i < DL_STYLES + 1; i++) {
        kit_text_styled(&c, 0, 4, "A", 1, (uint8_t)i, (uint8_t)(i + 20), false);
    }
    Walk w = walk(&list, false);
    report("record_styled_slots", w.texts == DL_STYLES + 1 && w.bad == 0 && !c.overflow,
           "a TEXT did not name the slot last set to its pair");
}

/* The (fg, bg, smooth) that the last STYLE before at set into slot, all ones if none did. */
static void slot_at(const uint32_t *words, int32_t at, uint32_t slot, uint32_t *fg, uint32_t *bg, uint32_t *smooth)
{
    *fg = *bg = *smooth = 0xffffffffu;
    for (int32_t i = 0; i < at;) {
        uint32_t head = words[i];
        if ((head & 0xffffu) == DL_STYLE && (words[i + 1] & 0xffu) == slot) {
            *fg = words[i + 2];
            *bg = words[i + 3];
            *smooth = words[i + 1] & DL_STYLE_SMOOTH;
        }
        i += (int32_t)(head >> 16);
    }
}

/* The same colours in both fonts, and a classic pair whose bg differs only in bit 1, must each get a
 * STYLE of their own: (1, 4) smooth against (1, 6) classic is TERM's FRIENDLY cursor case. */
static void record_styled_fonts(void)
{
    static const uint8_t fg[4] = {7, 7, 1, 1};
    static const uint8_t bg[4] = {9, 9, 4, 6};
    static const bool smooth[4] = {true, false, true, false};
    uint32_t words[LIST_WORDS];
    DlList list = {words, LIST_WORDS, 0};
    KitCanvas c = {pixels, W, H, {0, 0, W, H}, &theme, 0, &list, false};
    int32_t texts = 0;
    bool ok = true;

    for (int32_t i = 0; i < 4; i++) {
        kit_text_styled(&c, 0, 4, "A", 1, fg[i], bg[i], smooth[i]);
    }
    for (int32_t at = 0; at < list.count; at += (int32_t)(words[at] >> 16)) {
        uint32_t f, b, s;
        if ((words[at] & 0xffffu) != DL_TEXT || texts >= 4) {
            continue;
        }
        slot_at(words, at, (words[at + 4] >> 8) & 0xffu, &f, &b, &s);
        ok = ok && f == fg[texts] && b == bg[texts] && (s != 0) == smooth[texts];
        texts++;
    }
    report("record_styled_fonts", ok && texts == 4 && !c.overflow,
           "a TEXT was drawn with another font's or colour's STYLE");
}

static void styled_pixel_classic(void)
{
    static uint8_t other[W * H];
    KitCanvas a = {pixels, W, H, {0, 0, W, H}, &theme, 0, 0, false};
    KitCanvas b = {other, W, H, {0, 0, W, H}, &theme, 0, 0, false};
    int32_t lit = 0;

    memset(pixels, 3, sizeof pixels);
    memset(other, 3, sizeof other);
    kit_text(&a, 5, 3, "Hi!", KIT_ROLE_INK, KIT_ROLE_FACE);
    kit_text_styled(&b, 5, 3, "Hi!xyz", 3, theme.role[KIT_ROLE_INK], theme.role[KIT_ROLE_FACE], true);
    for (int32_t i = 0; i < W * H; i++) {
        lit += pixels[i] == theme.role[KIT_ROLE_INK];
    }
    report("styled_pixel_classic", memcmp(pixels, other, sizeof pixels) == 0 && lit > 10,
           "pixel mode drew other than kit_text, or drew past the count");
}

static void theme_text_map(void)
{
    uint8_t reply[GUI_THEME_REPLY_TEXT_BYTES];
    struct KitTheme t;
    bool ok;

    memset(&t, 0, sizeof t);
    for (int32_t i = 0; i < (int32_t)sizeof reply; i++) {
        reply[i] = (uint8_t)(100 + i);
    }
    ok = kit_theme_parse(reply, GUI_THEME_REPLY_TEXT_BYTES, &t) == 0 && t.has_text;
    for (int32_t i = 0; i < 16; i++) {
        ok = ok && t.text[i] == reply[GUI_THEME_REPLY_BYTES + i] && t.role[i] == reply[i];
    }
    memset(&t, 0, sizeof t);
    ok = ok && kit_theme_parse(reply, GUI_THEME_REPLY_BYTES, &t) == 0 && !t.has_text && t.role[3] == reply[3];
    ok = ok && kit_theme_parse(reply, GUI_THEME_REPLY_BYTES - 1, &t) < 0;
    report("theme_text_map", ok, "console colours not parsed, or a 20 byte reply set has_text");
}

void check_styled(void)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(10 + i);
    }
    record_styled_smooth();
    record_styled_slots();
    record_styled_fonts();
    styled_pixel_classic();
    theme_text_map();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
