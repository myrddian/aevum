/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Dialogs and the file dialog on the V2 desktop, a 400 x 300 window fed event words through
 * kit_window_input. The file checks use the fixture folder /WORK/FD that kit.py installs: A.SPR,
 * B.MUS and the empty folder SUB. Positions follow the layout in kit.h and the file dialog's:
 * a 24 high path field at the top of the content, the list 28 below it in 16 pixel rows. */

#define W 400
#define H 304 /* 300 rounded up to whole 16 pixel cells, as kit_window_open does */
#define KEY_ENTER 40u
#define KEY_ESCAPE 41u
#define KEY_BACKSPACE 42u
#define KEY_DOWN 81u
#define KEY_UP 82u
#define MARGIN 8
#define TITLE_H 22
#define ROW_H 16

/* Counts the button events that reach it. */
typedef struct {
    KitObject base;
    int32_t buttons;
} Sink;

static bool sink_event(KitObject *self, const KitEvent *e)
{
    if (e->kind == KIT_EV_BUTTON) {
        ((Sink *)self)->buttons++;
    }
    return false;
}

static const KitClassTable sink_class = {KIT_OBJECT_V1, "Sink", sizeof(Sink), 0, 0, 0, 0, 0, sink_event, 0, 0};

int32_t dlg_activated;
int32_t dlg_closed;
int32_t dlg_command;

void dlg_note(KitObject *object, uint32_t what, int32_t command, void *owner)
{
    (void)object;
    (void)owner;
    dlg_activated += what == KIT_ACTIVATED;
    dlg_closed += what == KIT_CLOSED;
    dlg_command = command;
}

static uint32_t dlg_motion(int32_t x, int32_t y)
{
    return 0x02000000u | (uint32_t)y << 10 | (uint32_t)x;
}

void dlg_click(KitWindow *kw, int32_t x, int32_t y)
{
    kit_window_input(kw, dlg_motion(x, y));
    kit_window_input(kw, 0x03010001u);
    kit_window_input(kw, 0x03000001u);
}

void dlg_tap(KitWindow *kw, uint32_t code)
{
    kit_window_input(kw, 0x01010000u | code);
    kit_window_input(kw, 0x01000000u | code);
}

void dlg_type(KitWindow *kw, const char *text)
{
    for (; *text; text++) {
        kit_window_input(kw, 0x07000000u | (uint8_t)*text);
    }
}

static void click_cancel(KitWindow *kw, KitObject *d)
{
    KitRect p = kit_dialog_panel(d);
    dlg_click(kw, p.x + p.w - MARGIN - 36, p.y + p.h - MARGIN - 12);
}

void dlg_click_ok(KitWindow *kw, KitObject *d)
{
    KitRect p = kit_dialog_panel(d);
    dlg_click(kw, p.x + p.w - MARGIN - 36 - 80, p.y + p.h - MARGIN - 12);
}

/* The row's centre in the file dialog's list. */
static void click_row(KitWindow *kw, KitObject *d, int32_t row)
{
    KitRect p = kit_dialog_panel(d);
    dlg_click(kw, p.x + MARGIN + 40, p.y + TITLE_H + MARGIN + 28 + row * ROW_H + ROW_H / 2);
}

bool dlg_text_is(KitObject *d, const char *want)
{
    KitValue v = {0, 0, 0};
    return kit_get(d, KIT_PROP_TEXT, &v) == 0 && v.text && strcmp(v.text, want) == 0;
}

KitWindow *dlg_opened(const char *name)
{
    KitWindow *kw = kit_window_open("Kit dialogs", W, H, 320, 200);
    if (!kw) {
        report(name, false, "kit_window_open");
    }
    /* The checks read the writable page, which holds the image only in pixels. */
    kit_window_draw_mode(kw, KIT_DRAW_PIXELS);
    dlg_activated = 0;
    dlg_closed = 0;
    return kw;
}

static KitObject *plain_dialog(KitWindow *kw)
{
    KitObject *label = kit_create("Label", 0, 0, 0);
    KitValue text = {KIT_VALUE_TEXT, 0, "Discard the changes?"};
    kit_set(label, KIT_PROP_TEXT, &text);
    KitObject *d = kit_dialog_open(kw, "Confirm", label, "OK", "Cancel");
    if (d) {
        d->notify = dlg_note;
        d->command = 9;
    }
    return d;
}

/* Clicks, keys and motion outside the panel reach the root's objects not at all, and the root
 * hears again once the dialog is closed. */
static void check_dialog_modal(void)
{
    KitWindow *kw = dlg_opened("dialog_modal");
    if (!kw) {
        return;
    }
    KitObject *sink = kit_create("Sink", 0, 0, 0);
    kit_window_root(kw, sink);
    KitObject *d = plain_dialog(kw);
    bool ok = d != 0;
    dlg_click(kw, 2, 2);
    dlg_click(kw, 390, 290);
    dlg_tap(kw, 4);
    ok = ok && ((Sink *)sink)->buttons == 0 && dlg_activated == 0 && dlg_closed == 0;
    click_cancel(kw, d);
    ok = ok && dlg_closed == 1 && dlg_command == 9;
    dlg_click(kw, 2, 2);
    ok = ok && ((Sink *)sink)->buttons == 2;
    kit_destroy(d);
    kit_window_close(kw);
    report("dialog_modal", ok, "input reached the root under a dialog, or not after it");
}

/* OK, Cancel and Escape each close the dialog and tell its owner, once. */
static void check_dialog_buttons(void)
{
    KitWindow *kw = dlg_opened("dialog_buttons");
    if (!kw) {
        return;
    }
    KitObject *d = plain_dialog(kw);
    dlg_click_ok(kw, d);
    bool ok = dlg_activated == 1 && dlg_closed == 0;
    kit_destroy(d);
    d = plain_dialog(kw);
    dlg_tap(kw, KEY_ESCAPE);
    ok = ok && dlg_activated == 1 && dlg_closed == 1;
    kit_destroy(d);
    d = plain_dialog(kw);
    dlg_tap(kw, KEY_ESCAPE);
    dlg_tap(kw, KEY_ESCAPE);
    ok = ok && dlg_closed == 2;
    kit_destroy(d);
    kit_window_close(kw);
    report("dialog_buttons", ok, "owner notifications for OK, Cancel or Escape");
}

/* The panel is centred in the window's current size, also after a resize. */
static void check_dialog_centre(void)
{
    KitWindow *kw = dlg_opened("dialog_centre");
    if (!kw) {
        return;
    }
    KitObject *d = plain_dialog(kw);
    KitRect p = kit_dialog_panel(d);
    bool ok = p.w > 0 && p.h > 0 && p.x + p.w / 2 == W / 2 && p.y + p.h / 2 == H / 2;
    kit_window_input(kw, 0x0B000000u | 320u << 11 | 480u);
    kit_window_step(kw);
    p = kit_dialog_panel(d);
    ok = ok && p.x + p.w / 2 == 240 && p.y + p.h / 2 == 160;
    kit_destroy(d);
    kit_window_close(kw);
    report("dialog_centre", ok, "panel not centred in the window");
}

KitObject *dlg_file(KitWindow *kw, const char *path, bool save)
{
    return kit_file_dialog(kw, save ? "Save" : "Open", path, save, dlg_note, 0, 4);
}

/* Down walks the list: the folder level's ".." first, then SUB before the files. */
static void check_file_list(void)
{
    KitWindow *kw = dlg_opened("file_list");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/FD", false);
    bool ok = d && dlg_text_is(d, "/WORK/FD");
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK");
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/FD/SUB");
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/FD/A.SPR");
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/FD/B.MUS");
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/FD/B.MUS");
    dlg_tap(kw, KEY_ENTER);
    ok = ok && dlg_activated == 1 && dlg_command == 4;
    kit_destroy(d);
    kit_window_close(kw);
    report("file_list", ok, "folder order, selection path or Enter on a file");
}

/* A double dlg_click enters SUB, and a double dlg_click on ".." comes back. */
static void check_file_enter_up(void)
{
    KitWindow *kw = dlg_opened("file_enter_up");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/FD", false);
    click_row(kw, d, 1);
    bool ok = dlg_text_is(d, "/WORK/FD/SUB") && dlg_activated == 0;
    click_row(kw, d, 1);
    ok = ok && dlg_text_is(d, "/WORK/FD/SUB") && dlg_activated == 0;
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/FD");
    click_row(kw, d, 0);
    click_row(kw, d, 0);
    ok = ok && dlg_text_is(d, "/WORK/FD") && dlg_activated == 0;
    dlg_tap(kw, KEY_DOWN);
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/FD/SUB");
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1 && dlg_closed == 0 && dlg_text_is(d, "/WORK/FD/SUB");
    kit_destroy(d);
    kit_window_close(kw);
    report("file_enter_up", ok, "entering a folder or going up");
}

/* A folder with nothing in it lists only "..", and OK still picks the folder. */
static void check_file_empty_folder(void)
{
    KitWindow *kw = dlg_opened("file_empty_folder");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/FD/SUB", false);
    dlg_tap(kw, KEY_DOWN);
    bool ok = dlg_text_is(d, "/WORK/FD");
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/FD");
    dlg_tap(kw, KEY_UP);
    ok = ok && dlg_text_is(d, "/WORK/FD");
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1;
    kit_destroy(d);
    kit_window_close(kw);
    report("file_empty_folder", ok, "listing or OK of an empty folder");
}

/* A path that names nothing lists nothing, stays editable and leaves OK disabled until the field
 * holds a valid path. */
static void check_file_missing(void)
{
    KitWindow *kw = dlg_opened("file_missing");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/NOPE", false);
    dlg_click_ok(kw, d);
    bool ok = d && dlg_activated == 0 && dlg_text_is(d, "/WORK/NOPE");
    dlg_tap(kw, KEY_DOWN);
    ok = ok && dlg_text_is(d, "/WORK/NOPE");
    dlg_type(kw, "X");
    ok = ok && dlg_text_is(d, "/WORK/NOPEX");
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 0;
    for (int i = 0; i < 6; i++) {
        dlg_tap(kw, KEY_BACKSPACE);
    }
    ok = ok && dlg_text_is(d, "/WORK");
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1;
    kit_destroy(d);
    kit_window_close(kw);
    report("file_missing", ok, "OK state or editing with a missing folder");
}

static uint8_t image[W * H];

static struct KitTheme theme_with(uint8_t first)
{
    struct KitTheme t;
    memset(&t, 0, sizeof t);
    for (int i = 0; i < KIT_ROLES; i++) {
        t.role[i] = (uint8_t)(first + i);
    }
    return t;
}

/* Whether every pixel the dialog drew, the ones that are not 0, is a role index of the theme. */
static bool only_roles(const struct KitTheme *t, int32_t *drawn)
{
    bool is_role[256];
    memset(is_role, 0, sizeof is_role);
    for (int i = 0; i < KIT_ROLES; i++) {
        is_role[t->role[i]] = true;
    }
    *drawn = 0;
    for (int32_t i = 0; i < W * H; i++) {
        if (image[i] && !is_role[image[i]]) {
            return false;
        }
        *drawn += image[i] != 0;
    }
    return true;
}

static void draw_with(KitObject *d, const struct KitTheme *theme)
{
    KitCanvas c = {image, W, H, {0, 0, W, H}, theme, 0};
    memset(image, 0, sizeof image);
    kit_draw(d, &c);
}

/* The dialog looks its roles up as it draws: with a theme of other role values in the canvas, every
 * pixel it draws is one of that theme's role indices and none is a colour of its own. */
static void check_dialog_theme(void)
{
    KitWindow *kw = dlg_opened("dialog_theme");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/FD", false);
    struct KitTheme a = theme_with(10);
    struct KitTheme b = theme_with(100);
    struct KitTheme c = theme_with(200);
    int32_t drawn;
    b.stamp = a.stamp + 1;
    draw_with(d, &a);
    bool ok = only_roles(&a, &drawn) && drawn > 1000;
    draw_with(d, &b);
    ok = ok && only_roles(&b, &drawn) && drawn > 1000;
    draw_with(d, &c);
    ok = ok && only_roles(&c, &drawn) && drawn > 1000;
    kit_destroy(d);
    kit_window_close(kw);
    report("dialog_theme", ok, "a pixel that is not one of the active theme's roles");
}

int check_dialogs(void)
{
    if (!kit_register(&sink_class)) {
        report("dialog_modal", false, "sink class");
        return 1;
    }
    check_dialog_modal();
    check_dialog_buttons();
    check_dialog_centre();
    check_file_list();
    check_file_enter_up();
    check_file_empty_folder();
    check_file_missing();
    check_dialog_theme();
    check_dialog_edges();
    Print("DIALOGS DONE\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
