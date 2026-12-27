/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../libgui/protocol.h"
#include "props.h"

/* PROPS FILE: shows the desktop object whose file is FILE and changes its name and icon. The desktop
 * starts it and keeps one for each object (system/gui/single_window.HC). It never opens the file: the
 * desktop reads it out and writes it (desktop.v1), so what the window shows is what the desktop has.
 * Save writes and closes. Cancel, Escape and the close box drop what was edited. Once a second it asks
 * again: an object changed elsewhere is shown afresh, unless it was edited here too. */

#define TURN_MS 50 /* the sleep between turns: soon enough for a key, and little work while idle */
#define TITLE_END " - Properties"

/* "NAME - Properties", with the name cut to what the title has room for. */
static void title(char *out, const char *name)
{
    size_t room = GUI_TITLE_BYTES - sizeof(TITLE_END);

    strncpy(out, name, room);
    out[room] = '\0';
    strcat(out, TITLE_END);
}

/* Asks for the object again and follows what became of it. */
static void refresh(PropsView *v, DesktopEntry *shown, DesktopEntry *latest)
{
    DesktopEntry now = *shown;
    int32_t status = props_request(DESKTOP_READ, &now);

    if (status == KERR_NOT_FOUND) {
        v->gone = true;
        v->locked = true;
        props_view_message(v, "This object is no longer there");
        props_view_enable(v);
        return;
    }
    if (status != 0) {
        return; /* the desktop is busy, so it is asked again */
    }
    *latest = now;
    if (memcmp(&now, shown, sizeof(now)) == 0 && !v->gone && !v->locked) {
        return;
    }
    v->gone = false;
    if (props_view_edited(v) && memcmp(&now, shown, sizeof(now)) != 0) {
        v->locked = true;
        props_view_message(v, "It was changed elsewhere, so not saved");
        props_view_enable(v);
    } else {
        *shown = now;
        props_view_take(v);
    }
}

/* Has the desktop write what was edited. Returns whether it did. */
static bool save(PropsView *v, DesktopEntry *shown, DesktopEntry *latest)
{
    DesktopEntry e = *shown;

    strcpy(e.name, props_view_name(v)); /* Save is on only for a name of 40 bytes at most */
    strcpy(e.icon, v->icon);
    int32_t status = props_request(DESKTOP_CHANGE, &e);
    if (status == 0) {
        return true;
    }
    if (status == KERR_EXISTS || status == KERR_NOT_FOUND) {
        refresh(v, shown, latest);
    } else if (status == KERR_BUSY) {
        props_view_message(v, "The desktop is busy. Try again");
    } else if (status == KERR_NO_SPACE) {
        props_view_message(v, "The disk is full. Nothing was changed");
    } else {
        props_view_message(v, "Could not write it. Nothing was changed");
    }
    return false;
}

/* Does what the user asked for. Returns whether the window is to close. */
static bool act(PropsView *v, DesktopEntry *shown, DesktopEntry *latest)
{
    PropsAct what = v->act;

    v->act = PROPS_NONE;
    if (what == PROPS_SAVE) {
        return save(v, shown, latest);
    }
    if (what == PROPS_OPEN) {
        DesktopEntry e = *latest;
        int32_t status = props_request(DESKTOP_ACTIVATE, &e);
        if (status == KERR_EXISTS || status == KERR_NOT_FOUND) {
            refresh(v, shown, latest);
        } else if (status == KERR_BUSY) {
            props_view_message(v, "The desktop is busy. Try again");
        }
    }
    return what == PROPS_CANCEL;
}

static void run(KitWindow *kw, PropsView *v, DesktopEntry *shown)
{
    DesktopEntry latest = *shown;
    uint32_t second = TimeMs() / 1000u;

    while (kit_window_step(kw) == 0) {
        if (v->act != PROPS_NONE && act(v, shown, &latest)) {
            break;
        }
        TaskSleep(TURN_MS);
        if (TimeMs() / 1000u != second) {
            second = TimeMs() / 1000u;
            refresh(v, shown, &latest);
        }
    }
}

int main(int argc, char **argv)
{
    static DesktopEntry shown;
    GuiSurfaceInfo pictures;
    char name[GUI_TITLE_BYTES];

    if (argc != 2 || strlen(argv[1]) >= sizeof(shown.path)) {
        Print("PROPS shows a desktop object. Right-click one and choose Properties.\n");
        return 1;
    }
    strcpy(shown.path, argv[1]);
    int32_t status = props_request(DESKTOP_READ, &shown);
    if (status != 0) {
        Print("PROPS: the desktop has no such object, error %d.\n", status);
        return 1;
    }
    PropsView *v = props_view(&shown);
    if (!v) {
        Print("PROPS: out of memory.\n");
        return 1;
    }
    title(name, shown.name);
    int32_t h = strcmp(shown.kind, "shadow") == 0 ? PROPS_SHADOW_H : PROPS_H;
    KitWindow *kw = kit_window_open(name, PROPS_W, h, PROPS_W, PROPS_H);
    if (!kw) {
        Print("PROPS: cannot open its window, error %d.\n", kit_window_open_status());
        return 1;
    }
    v->window = kw;
    if (gui_surface_stock(kit_window_gui(kw), GUI_STOCK_OBJECTS, &pictures) == 0) {
        v->pictures = pictures.surface;
        v->key = pictures.key;
    }
    kit_window_root(kw, (KitObject *)v);
    props_view_take(v);
    run(kw, v, &shown);
    kit_window_close(kw);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
