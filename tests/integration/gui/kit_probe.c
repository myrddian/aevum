/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <aevum.h>
#include <aevum_gui.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* LIBKIT on an in-memory canvas: no desktop is needed. Each check prints PASS or FAIL with a name.
 * With the argument theme the probe is a desktop client instead (see check_theme_event). */

static int inits;
static int destroys;

static void probe_init(KitObject *self)
{
    inits++;
    self->flags = 0xA5;
}

static void probe_destroy(KitObject *self)
{
    (void)self;
    destroys++;
}

static const KitClassTable probe_class = {KIT_OBJECT_V2, "Probe", 64, probe_init, probe_destroy, 0, 0, 0, 0, 0, 0};

void report(const char *name, bool ok, const char *detail)
{
    Print(ok ? "PASS %s\n" : "FAIL %s %s\n", name, detail);
}

static void check_create_unknown(void)
{
    report("create_unknown", kit_create("NoSuchClass", 0, 0, 0) == 0, "created an unknown class");
}

static void check_register_create(void)
{
    bool ok = kit_register(&probe_class);
    KitObject *o = ok ? kit_create("Probe", 0, 0, 7) : 0;
    ok = ok && o && inits == 1 && o->flags == 0xA5 && o->command == 7 && strcmp(o->table->name, "Probe") == 0;
    ok = ok && !kit_register(&probe_class);
    if (o) {
        kit_destroy(o);
    }
    report("register_create", ok && destroys == 1, "registry or init or destroy");
}

static struct KitTheme theme;
static uint8_t pixels[16 * 16];

static KitCanvas canvas_for(KitRect clip)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(10 + i);
    }
    memset(pixels, 0, sizeof pixels);
    KitCanvas c = {pixels, 16, 16, clip, &theme};
    return c;
}

static int count(uint8_t value)
{
    int n = 0;
    for (int i = 0; i < 256; i++) {
        n += pixels[i] == value;
    }
    return n;
}

static void check_fill_clips(void)
{
    KitCanvas c = canvas_for((KitRect){4, 4, 8, 8});
    KitRect all = {-4, -4, 40, 40};
    kit_fill(&c, all, KIT_ROLE_ACCENT);
    bool ok = count(theme.role[KIT_ROLE_ACCENT]) == 64 && pixels[4 * 16 + 4] == 25 && pixels[3 * 16 + 4] == 0;
    report("fill_clips", ok, "wrong pixel count");
}

static void check_bevel_edges(void)
{
    KitCanvas c = canvas_for((KitRect){0, 0, 16, 16});
    kit_bevel(&c, (KitRect){0, 0, 8, 8}, true);
    bool ok = pixels[0] == theme.role[KIT_ROLE_LIGHT] && pixels[7 * 16 + 7] == theme.role[KIT_ROLE_DARK] &&
              pixels[3 * 16 + 3] == theme.role[KIT_ROLE_FACE] && pixels[8] == 0;
    kit_bevel(&c, (KitRect){8, 8, 8, 8}, false);
    ok = ok && pixels[8 * 16 + 8] == theme.role[KIT_ROLE_DARK] && pixels[15 * 16 + 15] == theme.role[KIT_ROLE_LIGHT];
    report("bevel_edges", ok, "edge roles");
}

static void check_text_clips(void)
{
    KitCanvas c = canvas_for((KitRect){0, 0, 8, 16});
    kit_text(&c, 0, 0, "AB", KIT_ROLE_INK, KIT_ROLE_FACE);
    int ink = count(theme.role[KIT_ROLE_INK]);
    int face = count(theme.role[KIT_ROLE_FACE]);
    /* One 8 x 16 cell fits in the clip: 128 pixels of ink and face together, and nothing past x 8. */
    bool ok = ink > 0 && ink + face == 128 && pixels[8] == 0;
    report("text_clips", ok, "glyph cell");
}

/* A glyph that the clip cuts draws, column for column, what the same glyph draws whole. */
static void check_text_cut(void)
{
    static uint8_t whole[16 * 16];
    KitCanvas c = canvas_for((KitRect){0, 0, 16, 16});
    kit_text(&c, 3, 0, "A", KIT_ROLE_INK, KIT_ROLE_FACE);
    memcpy(whole, pixels, sizeof whole);
    c = canvas_for((KitRect){0, 0, 7, 16});
    kit_text(&c, 3, 0, "A", KIT_ROLE_INK, KIT_ROLE_FACE);
    bool ok = count(theme.role[KIT_ROLE_INK]) > 0;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            ok = ok && pixels[y * 16 + x] == (x < 7 ? whole[y * 16 + x] : 0);
        }
    }
    report("text_cut", ok, "cut glyph differs from the whole one");
}

static void check_icon(void)
{
    static uint8_t bitmap[256];
    memset(bitmap, 0, sizeof bitmap);
    bitmap[0] = 99;
    bitmap[1] = 98;
    theme.icons = bitmap;
    theme.icon_count = 1;
    KitCanvas c = canvas_for((KitRect){0, 0, 16, 16});
    theme.icons = bitmap;
    theme.icon_count = 1;
    kit_icon(&c, 2, 3, 0, false);
    bool ok = pixels[3 * 16 + 2] == 99 && pixels[3 * 16 + 3] == 98 && count(0) == 254;
    kit_icon(&c, 2, 8, 0, true);
    ok = ok && pixels[8 * 16 + 2] == theme.role[KIT_ROLE_DARK] && pixels[8 * 16 + 3] == 0;
    kit_icon(&c, 0, 0, 5, false);
    theme.icons = 0;
    theme.icon_count = 0;
    report("icon_draws", ok, "icon pixels");
}

/* An icon cut by the clip and the canvas edges draws only its visible part, from the right rows and
 * columns of the bitmap, and a disabled one keeps its pattern relative to the icon. */
static void check_icon_clipped(void)
{
    static uint8_t bitmap[256];
    for (int i = 0; i < 256; i++) {
        bitmap[i] = (uint8_t)(i % 7 + 1);
    }
    KitCanvas c = canvas_for((KitRect){2, 1, 12, 12});
    theme.icons = bitmap;
    theme.icon_count = 1;
    kit_icon(&c, -3, -5, 0, false);
    bool ok = true;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            bool in = x >= 2 && x < 13 && y >= 1 && y < 11;
            ok = ok && pixels[y * 16 + x] == (in ? bitmap[(y + 5) * 16 + x + 3] : 0);
        }
    }
    c = canvas_for((KitRect){0, 0, 16, 16});
    kit_icon(&c, 9, 8, 0, true);
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            bool lit = x >= 9 && y >= 8 && !((x - 9 + y - 8) & 1);
            ok = ok && pixels[y * 16 + x] == (lit ? theme.role[KIT_ROLE_DARK] : 0);
        }
    }
    theme.icons = 0;
    theme.icon_count = 0;
    report("icon_clipped", ok, "clipped icon pixels");
}

static bool decoded(uint32_t word, KitEventKind kind, int32_t x, int32_t y, uint32_t code, bool pressed)
{
    KitEvent e;
    return kit_decode(word, &e) && e.kind == kind && e.x == x && e.y == y && e.code == code && e.pressed == pressed;
}

static void check_decode_words(void)
{
    KitEvent e;
    bool ok = decoded(0x02000000u | 10u << 10 | 20u, KIT_EV_MOTION, 20, 10, 0, false);
    ok = ok && decoded(0x03010001u, KIT_EV_BUTTON, 0, 0, 1, true);
    ok = ok && decoded(0x03000001u, KIT_EV_BUTTON, 0, 0, 1, false);
    ok = ok && decoded(0x01010043u, KIT_EV_KEY, 0, 0, 0x43, true);
    ok = ok && decoded(0x07000041u, KIT_EV_CHAR, 0, 0, 'A', false);
    ok = ok && decoded(0x0A000123u, KIT_EV_MENU, 0, 0, 0x123, false);
    ok = ok && decoded(0x0B000000u | 600u << 11 | 400u, KIT_EV_RESIZE, 400, 600, 0, false);
    ok = ok && decoded(0x0C000000u, KIT_EV_THEME, 0, 0, 0, false);
    ok = ok && decoded(0x0D000000u, KIT_EV_CLOSE, 0, 0, 0, false);
    ok = ok && decoded(0x0E000001u, KIT_EV_FOCUS, 0, 0, 0, true) && decoded(0x0E000000u, KIT_EV_FOCUS, 0, 0, 0, false);
    ok = ok && !kit_decode(0x09000000u, &e) && !kit_decode(0, &e);
    report("decode_words", ok, "event word");
}

static void check_theme_no_desktop(void)
{
    struct KitTheme t;
    report("theme_no_desktop", kit_theme_load(0, &t) < 0, "loaded a theme with no desktop");
}

/* As a desktop client on Friendly: the roles and the toolbar icons load, then READY is printed and
 * kit.py gives theme WORK on the command line. The window must receive the theme-changed event,
 * after which the roles are Workstation's black and white under a new stamp. */
#define THEME_WAITS 3000

static bool theme_waited(GuiWindow *w)
{
    uint32_t event = 0;
    for (int i = 0; i < THEME_WAITS; i++) {
        int32_t got = gui_poll(w, &event);
        if (got < 0) {
            return false;
        }
        if (got > 0 && event == 0x0C000000u) {
            return true;
        }
        if (got == 0) {
            TaskSleep(10);
        }
    }
    return false;
}

static int check_theme_event(void)
{
    GuiWindow w;
    struct KitTheme before;
    struct KitTheme after;
    memset(&w, 0, sizeof w);
    if (gui_open(&w, "Kit", 64, 16) != 0) {
        report("theme_load", false, "gui_open");
        return 1;
    }
    bool ok = kit_theme_load(&w, &before) == 0 && before.role[KIT_ROLE_FACE] == 75 &&
              before.role[KIT_ROLE_INK] == 64 && before.icon_surface > 0 && before.icon_count == KIT_ICONS &&
              before.has_text;
    report("theme_load", ok, "Friendly roles or toolbar icons");
    Print("READY\n");
    ok = theme_waited(&w) && kit_theme_load(&w, &after) == 0 && after.stamp != before.stamp &&
         after.role[KIT_ROLE_FACE] == 0 && after.role[KIT_ROLE_INK] == 15;
    report("theme_event", ok, "no theme event or roles unchanged");
    gui_close(&w);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "theme") == 0) {
        return check_theme_event();
    }
    if (argc > 1 && strcmp(argv[1], "themepoll") == 0) {
        return check_theme_poll();
    }
    if (argc > 1 && strcmp(argv[1], "window") == 0) {
        return check_window();
    }
    if (argc > 1 && strcmp(argv[1], "dialogtheme") == 0) {
        return check_dialog_live();
    }
    if (argc > 1 && strcmp(argv[1], "dialogs") == 0) {
        return check_dialogs();
    }
    if (argc > 1 && strcmp(argv[1], "sizing") == 0) {
        return check_sizing();
    }
    if (argc > 1 && strcmp(argv[1], "expose") == 0) {
        return check_expose();
    }
    check_create_unknown();
    check_register_create();
    check_query();
    check_fill_clips();
    check_bevel_edges();
    check_text_clips();
    check_text_cut();
    check_icon();
    check_icon_clipped();
    check_decode_words();
    check_theme_no_desktop();
    check_containers();
    check_controls();
    check_views();
    check_table();
    check_routing();
    check_tiny_place();
    check_styled();
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
