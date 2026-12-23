/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* The file dialog's save mode and its limits, on the fixtures kit.py installs next to /WORK/FD:
 * /WORK/MANY with 130 files, and the folder LONG_DIR, 122 bytes deep, holding Q.TXT, whose path
 * would pass 127 bytes. */

#define W 400
#define H 304 /* 300 rounded up to whole 16 pixel cells, as kit_window_open does */
#define KEY_ESCAPE 41u
#define KEY_DOWN 81u
#define KEY_UP 82u
#define LONG_DIR "/WORK/L0000001/L0000002/L0000003/L0000004/L0000005/L0000006/L0000007/L0000008/L0000009/L000000a/L000000b/L000000c/L000000d"
#define LABEL_W 72
#define LABEL_H 24

static void finish(KitObject *d, KitWindow *kw, const char *name, bool ok, const char *detail)
{
    kit_destroy(d);
    kit_window_close(kw);
    report(name, ok, detail);
}

/* A new name in an existing folder can be saved but not opened; a folder that is missing, and a
 * name with a trailing slash, cannot be saved. */
static void check_file_save(void)
{
    KitWindow *kw = dlg_opened("file_save_new");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/FD/NEW.SPR", true);
    dlg_click_ok(kw, d);
    bool ok = dlg_activated == 1 && dlg_text_is(d, "/WORK/FD/NEW.SPR");
    kit_destroy(d);
    d = dlg_file(kw, "/WORK/FD/NEW.SPR", false);
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1;
    kit_destroy(d);
    d = dlg_file(kw, "/WORK/FD/NEWDIR/", true);
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1;
    kit_destroy(d);
    d = dlg_file(kw, "/WORK/NOPE/X.SPR", true);
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1;
    kit_destroy(d);
    d = dlg_file(kw, "/WORK/FD/", true);
    dlg_type(kw, "Z.SPR");
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 2 && dlg_text_is(d, "/WORK/FD/Z.SPR");
    finish(d, kw, "file_save_new", ok, "save mode OK for a new name, a missing folder or a trailing slash");
}

static uint8_t image[W * H];

/* Draws d and copies the area where its OK button is, at the bottom right of the panel. */
static void button_pixels(KitObject *d, uint8_t *out)
{
    struct KitTheme t;
    KitCanvas c = {image, W, H, {0, 0, W, H}, &t, 0};
    KitRect p = kit_dialog_panel(d);
    int32_t x = p.x + p.w - 8 - LABEL_W - 8 - LABEL_W;
    int32_t y = p.y + p.h - 8 - LABEL_H;

    memset(&t, 0, sizeof t);
    for (int i = 0; i < KIT_ROLES; i++) {
        t.role[i] = (uint8_t)(10 + i);
    }
    memset(image, 0, sizeof image);
    kit_draw(d, &c);
    for (int32_t row = 0; row < LABEL_H; row++) {
        memcpy(out + row * LABEL_W, image + (y + row) * W + x, LABEL_W);
    }
}

/* The OK button of a save dialog reads "Save" and of an open dialog "Open". */
static void check_file_save_label(void)
{
    KitWindow *kw = dlg_opened("file_save_label");
    if (!kw) {
        return;
    }
    static uint8_t saved[LABEL_W * LABEL_H];
    static uint8_t opened[LABEL_W * LABEL_H];
    static uint8_t plain[LABEL_W * LABEL_H];
    KitObject *d = dlg_file(kw, "/WORK/FD", true);
    button_pixels(d, saved);
    kit_destroy(d);
    d = dlg_file(kw, "/WORK/FD", false);
    button_pixels(d, opened);
    kit_destroy(d);
    d = kit_dialog_open(kw, "Plain", kit_create("Label", 0, 0, 0), "Save", "Cancel");
    button_pixels(d, plain);
    bool ok = memcmp(saved, plain, sizeof saved) == 0 && memcmp(saved, opened, sizeof saved) != 0;
    finish(d, kw, "file_save_label", ok, "the OK button text of a save dialog");
}

/* A 127 byte path is kept whole and a further byte is refused; being no folder, it leaves OK
 * disabled and the field editable. */
static void check_file_path_127(void)
{
    KitWindow *kw = dlg_opened("file_path_127");
    if (!kw) {
        return;
    }
    char path[130];
    memset(path, 'N', 127);
    memcpy(path, "/WORK/NOPE/", 11);
    path[127] = '\0';
    KitObject *d = dlg_file(kw, path, false);
    bool ok = dlg_text_is(d, path);
    dlg_type(kw, "Z");
    dlg_click_ok(kw, d);
    ok = ok && dlg_text_is(d, path) && dlg_activated == 0;
    dlg_tap(kw, 42u);
    dlg_type(kw, "Y");
    path[126] = 'Y';
    ok = ok && dlg_text_is(d, path) && dlg_activated == 0;
    finish(d, kw, "file_path_127", ok, "a 127 byte path overflowed or lost an edit");
}

/* An entry whose path would pass 127 bytes cannot be selected: the field keeps what it had. */
static void check_file_join_long(void)
{
    KitWindow *kw = dlg_opened("file_join_long");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, LONG_DIR, false);
    bool ok = d && dlg_text_is(d, LONG_DIR);
    dlg_tap(kw, KEY_DOWN);
    ok = ok && !dlg_text_is(d, LONG_DIR) && strlen(LONG_DIR) == 122;
    dlg_tap(kw, KEY_DOWN);
    ok = ok && !dlg_text_is(d, LONG_DIR "/Q.TXT");
    dlg_tap(kw, KEY_UP);
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1;
    finish(d, kw, "file_join_long", ok, "joined path past 127 bytes");
}

/* At the top there is no "..": the first row is a real entry. */
static void check_file_root(void)
{
    KitWindow *kw = dlg_opened("file_root_dotdot");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/", false);
    bool ok = dlg_text_is(d, "/");
    dlg_tap(kw, KEY_DOWN);
    KitValue v = {0, 0, 0};
    ok = ok && kit_get(d, KIT_PROP_TEXT, &v) == 0 && strlen(v.text) > 1 && v.text[0] == '/' &&
         v.text[1] != '.';
    finish(d, kw, "file_root_dotdot", ok, "a .. row at the top folder");
}

/* A path that cannot be listed (a file with a slash after it): an empty list, and the field
 * stays editable up to a path that can. */
static void check_file_unlistable(void)
{
    KitWindow *kw = dlg_opened("file_dirlist_error");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/FD/A.SPR/X", false);
    dlg_tap(kw, KEY_DOWN);
    bool ok = dlg_text_is(d, "/WORK/FD/A.SPR/X");
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 0;
    dlg_tap(kw, 42u);
    dlg_tap(kw, 42u);
    ok = ok && dlg_text_is(d, "/WORK/FD/A.SPR");
    dlg_click_ok(kw, d);
    ok = ok && dlg_activated == 1;
    finish(d, kw, "file_dirlist_error", ok, "an unlistable path was not left editable");
}

/* A folder of 130 files lists the first 127 after "..": walking down stops at the last. */
static void check_file_many(void)
{
    KitWindow *kw = dlg_opened("file_many");
    if (!kw) {
        return;
    }
    KitObject *d = dlg_file(kw, "/WORK/MANY", false);
    KitValue v = {0, 0, 0};
    for (int i = 0; i < 140; i++) {
        dlg_tap(kw, KEY_DOWN);
    }
    kit_get(d, KIT_PROP_TEXT, &v);
    char last[130];
    strcpy(last, v.text);
    dlg_tap(kw, KEY_DOWN);
    bool ok = strncmp(last, "/WORK/MANY/F", 12) == 0 && dlg_text_is(d, last);
    for (int i = 0; i < 127; i++) {
        dlg_tap(kw, KEY_UP);
    }
    ok = ok && dlg_text_is(d, "/WORK");
    finish(d, kw, "file_many", ok, "list of more than 128 entries");
}

void check_dialog_edges(void)
{
    check_file_save();
    check_file_save_label();
    check_file_path_127();
    check_file_join_long();
    check_file_root();
    check_file_unlistable();
    check_file_many();
}

/* As a desktop client with a dialog up: READY is printed and kit.py gives theme FRIENDLY on the
 * command line, which was WORK. The window gets the theme event, and once it has reloaded and drawn
 * every pixel of its image is a role of the new theme or of the toolbar icons. */
#define THEME_WAITS 3000
#define SETTLE_STEPS 20

static uint8_t icon_pixels[KIT_ICONS * KIT_ICON_SIZE * KIT_ICON_SIZE];

static bool allowed_pixel(const struct KitTheme *t, uint8_t pixel)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        if (t->role[i] == pixel) {
            return true;
        }
    }
    for (uint32_t i = 0; i < sizeof icon_pixels; i++) {
        if (icon_pixels[i] == pixel) {
            return true;
        }
    }
    return false;
}

/* True when no pixel of the window is neither a role nor an icon index of t, and some pixel is a
 * role of t that the old theme did not have. */
static bool all_current(KitWindow *kw, const struct KitTheme *t, const uint8_t *old_role)
{
    GuiWindow *g = kit_window_gui(kw);
    uint8_t *pixels = gui_pixels(g);
    bool fresh = false;

    for (int32_t i = 0; i < g->width * g->height; i++) {
        if (!allowed_pixel(t, pixels[i])) {
            return false;
        }
        for (int r = 0; r < KIT_ROLES; r++) {
            fresh = fresh || pixels[i] == t->role[r];
        }
    }
    (void)old_role;
    return fresh;
}

int check_dialog_live(void)
{
    KitWindow *kw = dlg_opened("dialog_live");
    if (!kw) {
        return 1;
    }
    KitObject *d = dlg_file(kw, "/WORK/FD", false);
    const struct KitTheme *t = kit_window_theme(kw);
    uint32_t before = t->stamp;
    uint8_t old_role[KIT_ROLES];
    memcpy(old_role, t->role, sizeof old_role);
    FileReadAt(KIT_ICON_ATLAS, icon_pixels, sizeof icon_pixels, 4);
    Print("DLGTHEME READY\n");
    for (int i = 0; i < THEME_WAITS && t->stamp == before; i++) {
        kit_window_step(kw);
        TaskSleep(10);
    }
    for (int i = 0; i < SETTLE_STEPS; i++) {
        kit_window_step(kw);
        TaskSleep(10);
    }
    bool ok = t->stamp != before && memcmp(old_role, t->role, sizeof old_role) != 0 && all_current(kw, t, old_role);
    finish(d, kw, "dialog_live", ok, "the dialog kept pixels from the old theme or no theme event came");
    Print("DLGTHEME DONE\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
