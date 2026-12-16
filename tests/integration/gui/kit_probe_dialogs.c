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
#define H 300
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

static int32_t activated;
static int32_t closed;
static int32_t last_command;

static void note(KitObject *object, uint32_t what, int32_t command, void *owner)
{
    (void)object;
    (void)owner;
    activated += what == KIT_ACTIVATED;
    closed += what == KIT_CLOSED;
    last_command = command;
}

static uint32_t motion(int32_t x, int32_t y)
{
    return 0x02000000u | (uint32_t)y << 10 | (uint32_t)x;
}

static void click(KitWindow *kw, int32_t x, int32_t y)
{
    kit_window_input(kw, motion(x, y));
    kit_window_input(kw, 0x03010001u);
    kit_window_input(kw, 0x03000001u);
}

static void tap(KitWindow *kw, uint32_t code)
{
    kit_window_input(kw, 0x01010000u | code);
    kit_window_input(kw, 0x01000000u | code);
}

static void type(KitWindow *kw, const char *text)
{
    for (; *text; text++) {
        kit_window_input(kw, 0x07000000u | (uint8_t)*text);
    }
}

static void click_cancel(KitWindow *kw, KitObject *d)
{
    KitRect p = kit_dialog_panel(d);
    click(kw, p.x + p.w - MARGIN - 36, p.y + p.h - MARGIN - 12);
}

static void click_ok(KitWindow *kw, KitObject *d)
{
    KitRect p = kit_dialog_panel(d);
    click(kw, p.x + p.w - MARGIN - 36 - 80, p.y + p.h - MARGIN - 12);
}

/* The row's centre in the file dialog's list. */
static void click_row(KitWindow *kw, KitObject *d, int32_t row)
{
    KitRect p = kit_dialog_panel(d);
    click(kw, p.x + MARGIN + 40, p.y + TITLE_H + MARGIN + 28 + row * ROW_H + ROW_H / 2);
}

static bool text_is(KitObject *d, const char *want)
{
    KitValue v = {0, 0, 0};
    return kit_get(d, KIT_PROP_TEXT, &v) == 0 && v.text && strcmp(v.text, want) == 0;
}

static KitWindow *opened(const char *name)
{
    KitWindow *kw = kit_window_open("Kit dialogs", W, H, 320, 200);
    if (!kw) {
        report(name, false, "kit_window_open");
    }
    activated = 0;
    closed = 0;
    return kw;
}

static KitObject *plain_dialog(KitWindow *kw)
{
    KitObject *label = kit_create("Label", 0, 0, 0);
    KitValue text = {KIT_VALUE_TEXT, 0, "Discard the changes?"};
    kit_set(label, KIT_PROP_TEXT, &text);
    KitObject *d = kit_dialog_open(kw, "Confirm", label, "OK", "Cancel");
    if (d) {
        d->notify = note;
        d->command = 9;
    }
    return d;
}

/* Clicks, keys and motion outside the panel reach the root's objects not at all, and the root
 * hears again once the dialog is closed. */
static void check_dialog_modal(void)
{
    KitWindow *kw = opened("dialog_modal");
    if (!kw) {
        return;
    }
    KitObject *sink = kit_create("Sink", 0, 0, 0);
    kit_window_root(kw, sink);
    KitObject *d = plain_dialog(kw);
    bool ok = d != 0;
    click(kw, 2, 2);
    click(kw, 390, 290);
    tap(kw, 4);
    ok = ok && ((Sink *)sink)->buttons == 0 && activated == 0 && closed == 0;
    click_cancel(kw, d);
    ok = ok && closed == 1 && last_command == 9;
    click(kw, 2, 2);
    ok = ok && ((Sink *)sink)->buttons == 2;
    kit_destroy(d);
    kit_window_close(kw);
    report("dialog_modal", ok, "input reached the root under a dialog, or not after it");
}

/* OK, Cancel and Escape each close the dialog and tell its owner, once. */
static void check_dialog_buttons(void)
{
    KitWindow *kw = opened("dialog_buttons");
    if (!kw) {
        return;
    }
    KitObject *d = plain_dialog(kw);
    click_ok(kw, d);
    bool ok = activated == 1 && closed == 0;
    kit_destroy(d);
    d = plain_dialog(kw);
    tap(kw, KEY_ESCAPE);
    ok = ok && activated == 1 && closed == 1;
    kit_destroy(d);
    d = plain_dialog(kw);
    tap(kw, KEY_ESCAPE);
    tap(kw, KEY_ESCAPE);
    ok = ok && closed == 2;
    kit_destroy(d);
    kit_window_close(kw);
    report("dialog_buttons", ok, "owner notifications for OK, Cancel or Escape");
}

/* The panel is centred in the window's current size, also after a resize. */
static void check_dialog_centre(void)
{
    KitWindow *kw = opened("dialog_centre");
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

static KitObject *file_dialog(KitWindow *kw, const char *path, bool save)
{
    return kit_file_dialog(kw, save ? "Save" : "Open", path, save, note, 0, 4);
}

/* Down walks the list: the folder level's ".." first, then SUB before the files. */
static void check_file_list(void)
{
    KitWindow *kw = opened("file_list");
    if (!kw) {
        return;
    }
    KitObject *d = file_dialog(kw, "/WORK/FD", false);
    bool ok = d && text_is(d, "/WORK/FD");
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK");
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/FD/SUB");
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/FD/A.SPR");
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/FD/B.MUS");
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/FD/B.MUS");
    tap(kw, KEY_ENTER);
    ok = ok && activated == 1 && last_command == 4;
    kit_destroy(d);
    kit_window_close(kw);
    report("file_list", ok, "folder order, selection path or Enter on a file");
}

/* A double click enters SUB, and a double click on ".." comes back. */
static void check_file_enter_up(void)
{
    KitWindow *kw = opened("file_enter_up");
    if (!kw) {
        return;
    }
    KitObject *d = file_dialog(kw, "/WORK/FD", false);
    click_row(kw, d, 1);
    bool ok = text_is(d, "/WORK/FD/SUB") && activated == 0;
    click_row(kw, d, 1);
    ok = ok && text_is(d, "/WORK/FD/SUB") && activated == 0;
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/FD");
    click_row(kw, d, 0);
    click_row(kw, d, 0);
    ok = ok && text_is(d, "/WORK/FD") && activated == 0;
    tap(kw, KEY_DOWN);
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/FD/SUB");
    click_ok(kw, d);
    ok = ok && activated == 1 && closed == 0 && text_is(d, "/WORK/FD/SUB");
    kit_destroy(d);
    kit_window_close(kw);
    report("file_enter_up", ok, "entering a folder or going up");
}

/* A folder with nothing in it lists only "..", and OK still picks the folder. */
static void check_file_empty_folder(void)
{
    KitWindow *kw = opened("file_empty_folder");
    if (!kw) {
        return;
    }
    KitObject *d = file_dialog(kw, "/WORK/FD/SUB", false);
    tap(kw, KEY_DOWN);
    bool ok = text_is(d, "/WORK/FD");
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/FD");
    tap(kw, KEY_UP);
    ok = ok && text_is(d, "/WORK/FD");
    click_ok(kw, d);
    ok = ok && activated == 1;
    kit_destroy(d);
    kit_window_close(kw);
    report("file_empty_folder", ok, "listing or OK of an empty folder");
}

/* A path that names nothing lists nothing, stays editable and leaves OK disabled until the field
 * holds a valid path. */
static void check_file_missing(void)
{
    KitWindow *kw = opened("file_missing");
    if (!kw) {
        return;
    }
    KitObject *d = file_dialog(kw, "/WORK/NOPE", false);
    click_ok(kw, d);
    bool ok = d && activated == 0 && text_is(d, "/WORK/NOPE");
    tap(kw, KEY_DOWN);
    ok = ok && text_is(d, "/WORK/NOPE");
    type(kw, "X");
    ok = ok && text_is(d, "/WORK/NOPEX");
    click_ok(kw, d);
    ok = ok && activated == 0;
    for (int i = 0; i < 6; i++) {
        tap(kw, KEY_BACKSPACE);
    }
    ok = ok && text_is(d, "/WORK");
    click_ok(kw, d);
    ok = ok && activated == 1;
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

static int32_t count_between(uint8_t low, uint8_t high)
{
    int32_t n = 0;
    for (int32_t i = 0; i < W * H; i++) {
        n += image[i] >= low && image[i] < high;
    }
    return n;
}

static void draw_with(KitObject *d, const struct KitTheme *theme)
{
    KitCanvas c = {image, W, H, {0, 0, W, H}, theme, 0};
    memset(image, 0, sizeof image);
    kit_draw(d, &c);
}

/* The dialog looks its roles up as it draws: with another theme in the canvas, a redraw uses the new
 * indices alone. */
static void check_dialog_theme(void)
{
    KitWindow *kw = opened("dialog_theme");
    if (!kw) {
        return;
    }
    KitObject *d = file_dialog(kw, "/WORK/FD", false);
    struct KitTheme a = theme_with(10);
    struct KitTheme b = theme_with(100);
    b.stamp = a.stamp + 1;
    draw_with(d, &a);
    bool ok = count_between(10, 26) > 1000 && count_between(100, 116) == 0;
    draw_with(d, &b);
    ok = ok && count_between(100, 116) > 1000 && count_between(10, 26) == 0;
    kit_destroy(d);
    kit_window_close(kw);
    report("dialog_theme", ok, "pixels not from the new theme's roles");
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
    Print("DIALOGS DONE\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
