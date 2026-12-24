/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_LIBKIT_INTERNAL_H
#define AEVUM_LIBKIT_INTERNAL_H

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
extern const KitClassTable kit_table_class;
extern const KitClassTable kit_popup_class;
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

/* kit_text, in the smooth font when smooth is set, as kit_text_styled draws it. */
void kit_text_face(KitCanvas *canvas, int32_t x, int32_t y, const char *text, uint8_t fg_role, uint8_t bg_role,
                   bool smooth);

/* Draws child with the clip narrowed to the child's area. */
void kit_draw_child(KitObject *child, KitCanvas *canvas);

/* Routes a motion, wheel, button, key, char or menu event among the visible children. Returns
 * whether a child consumed it, and false for the other kinds. */
bool kit_route(KitPointer *p, KitObject *const *visible, int32_t count, const KitEvent *e);

/* Sends a theme, timer or focus event to every child. */
bool kit_broadcast(KitObject *const *children, int32_t count, const KitEvent *e);

/* KIT_PROP_FOCUS for a container: points the keys at the child among children that is or holds
 * value's object. Returns 0, or KIT_NO_PROPERTY when none does. */
int32_t kit_focus_child(KitPointer *p, KitObject *const *children, int32_t count, const KitValue *value);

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

/* Recording a canvas's calls into its list (record.c). seen is a non-empty part of the canvas inside
 * its clip; text is count glyphs from x. Each emits the canvas's clip first when it differs from the
 * last emitted to that list, and sets overflow, recording nothing, when a command does not fit. */
/* True, and canvas->overflow set, once the canvas's list has overflowed, through any canvas. */
bool kit_record_full(KitCanvas *canvas);
void kit_record_fill(KitCanvas *canvas, KitRect seen, uint8_t color);
void kit_record_text(KitCanvas *canvas, int32_t x, int32_t y, const char *text, int32_t count, uint8_t fg, uint8_t bg,
                     bool smooth);
void kit_record_pixels(KitCanvas *canvas, KitRect seen, int32_t key);
void kit_record_surface(KitCanvas *canvas, int32_t surface, KitRect source, int32_t x, int32_t y, int32_t key);
void kit_record_command(KitCanvas *canvas, const uint32_t *words, int32_t count);
/* The part of area inside the clip and the canvas, with w or h 0 when there is none (canvas.c). */
KitRect kit_visible(const KitCanvas *canvas, KitRect area);
/* The icon atlas's bitmaps, read at the first call, or null (theme.c). */
const uint8_t *kit_atlas(void);
/* Forgets the list being recorded, so that the next command emits its clip and styles afresh: for a
 * list that starts over, which its count alone may not show. */
void kit_record_forget(void);

/* Folder listing for the file dialog (folderlist.c). Paths are at most KIT_PATH_MAX bytes. */
#define KIT_PATH_MAX 127
#define KIT_NAME_MAX 63
#define KIT_ENTRY_MAX 128

typedef struct {
    char name[KIT_NAME_MAX + 1];
    bool is_dir;
} KitDirEntry;

/* Writes dir and name as one path. Returns false, writing nothing, when it would pass KIT_PATH_MAX. */
bool kit_path_join(char *out, const char *dir, const char *name);
/* The folder that holds path: "/" for a top level name. out holds KIT_PATH_MAX + 1 bytes. */
void kit_path_parent(char *out, const char *path);
bool kit_is_folder(const char *path);
bool kit_exists(const char *path);
/* Lists folder into out, at most max entries: ".." first except at "/", then the folders, then the
 * files, each group in directory order. Names over KIT_NAME_MAX bytes are left out. Returns the
 * count, or -1 when the folder cannot be listed. */
int32_t kit_dir_read(const char *folder, KitDirEntry *out, int32_t max);

/* A dialog's content asks for the dialog to close with OK, which it does when OK is enabled. */
void kit_dialog_accept(KitObject *dialog);

/* A window's damage (damage.c): at most KIT_DAMAGE_MAX rectangles. kit_damage_add takes a rectangle
 * within the image and not empty: one whose bounds with another cover no more pixels than the two
 * apart, as when one holds the other or they meet along a whole side, joins it; one more than fits
 * joins every rectangle into one. Others may overlap, and their overlap is drawn twice. */
#define KIT_DAMAGE_MAX 4

typedef struct {
    KitRect rect[KIT_DAMAGE_MAX];
    int32_t count;
} KitDamage;

void kit_damage_add(KitDamage *d, KitRect r);

/* The event a window is handling (damage.c). The window gives each event to an object between
 * kit_scope_begin and kit_scope_end. Meanwhile kit_damage counts a claim, and kit_event marks the
 * scope unclaimed when an object consumes the event without one, as kit_notify_as does when an
 * owner's notify makes none: an unclaimed event redraws the whole window. A notify's claims are
 * its owner's alone, so kit_scope_told, after one, takes them back off the count: a notify that the
 * owner's own handler set off, and claimed, says nothing of what that handler changed. kit_scope_all,
 * which kit_window_scoped is, counts a claim and clears the mark. Outside a scope these do nothing. */
typedef struct KitScope {
    KitWindow *window;
    struct KitScope *outer;
    uint32_t claims;
    bool unclaimed;
} KitScope;

void kit_scope_begin(KitScope *s, KitWindow *kw);
void kit_scope_end(KitScope *s);
uint32_t kit_scope_claims(void);
void kit_scope_unclaimed(void);
void kit_scope_told(uint32_t claims);
void kit_scope_all(KitWindow *kw);

/* The window's menu tree (menu.c): kit_window_keep_menu frees the one it held unless it is m, and
 * kit_window_close frees the last with kit_menu_free. */
KitMenu *kit_window_menu(KitWindow *kw);
void kit_window_keep_menu(KitWindow *kw, KitMenu *m);
void kit_menu_free(KitMenu *m);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
