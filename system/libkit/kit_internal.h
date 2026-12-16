/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_LIBKIT_INTERNAL_H
#define CONS32_LIBKIT_INTERNAL_H

#include "kit.h"

/* Shared by the built-in container classes. Not part of the library's interface. */

#define KIT_MAX_CHILDREN 16

extern const KitClassTable kit_stack_class;
extern const KitClassTable kit_split_class;
extern const KitClassTable kit_tabs_class;
extern const KitClassTable kit_label_class;
extern const KitClassTable kit_button_class;
extern const KitClassTable kit_iconbar_class;
extern const KitClassTable kit_tooltip_class;
extern const KitClassTable kit_scrollbar_class;
extern const KitClassTable kit_status_class;
extern const KitClassTable kit_tree_class;
extern const KitClassTable kit_list_class;
extern const KitClassTable kit_textfield_class;
extern const KitClassTable kit_dialog_class;
extern const KitClassTable kit_filepicker_class;

/* What a container knows of the pointer: where it last was, the child a press went to (which gets
 * the motion and the release until the button is up), the child that gets the keys, and the child
 * that had the last motion, which gets the next one too when the pointer leaves it. */
typedef struct {
    int32_t x, y;
    KitObject *grab;
    KitObject *focus;
    KitObject *hover;
} KitPointer;

bool kit_inside(KitRect area, int32_t x, int32_t y);

/* Draws child with the clip narrowed to the child's area. */
void kit_draw_child(KitObject *child, KitCanvas *canvas);

/* Routes a motion, wheel, button, key, char or menu event among the visible children. Returns
 * whether a child consumed it, and false for the other kinds. */
bool kit_route(KitPointer *p, KitObject *const *visible, int32_t count, const KitEvent *e);

/* Sends a theme, timer or focus event to every child. */
bool kit_broadcast(KitObject *const *children, int32_t count, const KitEvent *e);

/* Drops a child that is going away from the pointer's memory. */
void kit_forget(KitPointer *p, const KitObject *child);

/* Shared by the row views (Tree and List). A double click is a second press on the same row with at
 * most one KIT_EV_TIMER tick (250 ms) since the first. */
#define KIT_ROW_H 16

typedef struct {
    int32_t row;
    int32_t ticks;
} KitClick;

void kit_click_reset(KitClick *c);
bool kit_click_press(KitClick *c, int32_t row); /* true when this press is the second of a double click */
void kit_click_tick(KitClick *c);

/* Narrows the canvas clip to area, returning the clip to restore. */
KitRect kit_clip_enter(KitCanvas *canvas, KitRect area);

/* Calls the object's owner with command in place of the object's own. */
void kit_notify_as(KitObject *object, uint32_t what, int32_t command);

/* A dialog's content asks for the dialog to close with OK, which it does when OK is enabled. */
void kit_dialog_accept(KitObject *dialog);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
