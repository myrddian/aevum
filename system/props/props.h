/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_PROPS_H
#define AEVUM_PROPS_H

#include <aevum.h>
#include <kernel.h>
#include <string.h>

#include "../gui/desktop_protocol.h"
#include "../libkit/kit.h"

/* PROPS: the Properties window of one desktop object (/BIN/PROPS). props.c is the program and what it
 * does with the object, view.c the window's contents and entry.c the requests to the desktop. */

#define PROPS_W 456
#define PROPS_H 368
#define PROPS_SHADOW_H 400 /* a shadow has one more row */

/* What the user asked for, which the program's loop does after the event. */
typedef enum { PROPS_NONE, PROPS_OPEN, PROPS_CANCEL, PROPS_SAVE } PropsAct;

/* Asks the desktop for action on *e over desktop.v1, trying again for a short while when it is busy, and
 * fills e in from its answer. Returns 0 or a negative KERR, with e as it was: KERR_NOT_FOUND when the
 * object is gone and KERR_EXISTS when it is not the version e->stamp names. */
int32_t props_request(uint32_t action, DesktopEntry *e);

typedef struct PropsView {
    KitObject base;
    KitWindow *window;
    KitObject *name; /* the text field */
    KitObject *open, *cancel, *save;
    KitObject *grab;       /* the control that a press went to, until the release */
    const DesktopEntry *shown; /* the object as the desktop had it when it was last taken over */
    char icon[16];         /* the icon chosen */
    const char *message;   /* beside the icon row's label, or null */
    bool locked;           /* gone or changed elsewhere: Save is off whatever is edited */
    bool gone;
    int32_t pictures; /* the desktop's surface of object pictures, or 0 */
    int32_t key;
    PropsAct act;
} PropsView;

/* The view of *shown, which must outlive it, or null when memory runs out. */
PropsView *props_view(const DesktopEntry *shown);
/* Shows *shown afresh, dropping what was edited. */
void props_view_take(PropsView *v);
void props_view_message(PropsView *v, const char *message);
/* Turns the buttons on and off for the state the view is in. */
void props_view_enable(PropsView *v);
bool props_view_edited(const PropsView *v);
const char *props_view_name(const PropsView *v);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
