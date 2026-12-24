/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_LIBKIT_WINDOW_H
#define AEVUM_LIBKIT_WINDOW_H

/* Part of kit.h, which includes it: LIBKIT's window host, dialogs and menus. */

/* Window host: a resizable LIBGUI window on DESKTOP (gui_open_kit) whose image a root object fills.
 * kit_window_open takes the window's title, its image size and its least size, loads the theme and
 * returns null on a failure. The window owns its root: kit_window_root destroys the previous one,
 * places the new one over the whole image and redraws, and kit_window_close destroys it with the
 * window. kit_window_step polls up to 16 event words and handles each as kit_window_input does,
 * sends the root a KIT_EV_TIMER every 250 ms of TimeMs, redraws what was damaged and presents it.
 * At each timer tick it also compares the desktop's theme stamp, so that a theme event the window
 * missed still reloads the theme and reaches the root as KIT_EV_THEME.
 * It returns 0 to go on, or a negative KERR once the window has closed; call it from the program's
 * loop with a short sleep between calls.
 *
 * kit_window_input handles one console event word, for programs that make their own: a resize
 * replaces the image (gui_resize) and places the root again, a theme change reloads the theme and
 * sends the root KIT_EV_THEME, a motion moves the pointer, and a button or wheel word goes to the
 * root at the pointer. A focus word reaches the root as KIT_EV_FOCUS. A close request from the
 * desktop's close box reaches the root as KIT_EV_CLOSE: a root that consumes it decides whether
 * and when to close, and otherwise kit_window_step returns KERR_NOT_FOUND from then on, as when
 * the desktop has closed the window.
 * Any event the root consumes, and every resize and theme change, damages the whole window, unless
 * what handled the event said what it changed (kit_damage, kit_window_scoped). Returns 0, or a
 * negative KERR when the image could not be replaced; unless the size was invalid the window then
 * tries again at the next step.
 *
 * kit_window_inputs handles several words as one poll's, which is what kit_window_step does with
 * the up to 16 it polls: every resize word only notes its size, and the last one is made once after
 * the others, so ten events of a drag cost one new image. Returns kit_window_input's result for that
 * resize, or 0. A failed resize is made again at the next kit_window_step. A theme change that the
 * desktop cannot answer keeps the previous theme and still redraws. kit_window_open asks for the
 * image rounded up to whole 8 by 16 pixel cells, which is the body the desktop gives the window, so
 * that the two agree until the first resize; read the image's size from kit_window_gui.
 *
 * kit_window_damage marks part of the image for the next step to draw, for a change the program
 * made itself. The step draws and presents up to 4 separate rectangles, so a change far from
 * another costs only its own pixels. Two whose bounds cover no more pixels than they do apart,
 * as when one holds the other or they meet along a whole side, are drawn as their bounds, as are
 * all of them when a fifth comes.
 * kit_damage, called while an event is handled, marks r as what the caller changed, and an empty r
 * as nothing changed. When every object that consumed the event, and every owner that one of them
 * notified, has called it, the window draws only what they marked; one that consumed the event or
 * took a notify without a call makes the whole window redraw, so a class or owner that says nothing
 * stays correct. LIBKIT's IconBar, Tree, List, ScrollBar, Button and Split mark their own areas;
 * an owner notified by one marks whatever it changed in turn, or the whole window redraws. Outside
 * an event kit_damage does nothing: use kit_window_damage there. kit_window_scoped, called while an
 * event is handled, says that everything the event changed so far has been marked with
 * kit_window_damage, whatever consumed it before. Keep whole redraws for changes of layout.
 *
 * kit_window_scroll moves the pixels already drawn within r by dy rows, down when dy is positive,
 * for content that moved as a whole, such as a view's text when it scrolls: the band that comes
 * into view is damaged, damage already marked within r is marked again where its pixels went, and
 * the step presents all of r without drawing the rest. Everything within r must move with it, so
 * leave out a scroll bar or a frame. When the modal object, or an overlay over r, would move too,
 * or dy is r's height or more, r is damaged instead. kit_scroll is kit_window_scroll on the window
 * whose event is being handled, and is a mark as kit_damage is; outside an event it does nothing.
 *
 * The window draws in one of two modes. With draw lists (gui.v1 type 17) the step records what it
 * draws as commands and sends them to the desktop, which draws the window's image; a scroll is
 * queued, up to 4 a step (a fifth damages r instead), and goes first in the step's list as a
 * COPY. A step longer than one list goes as several, and the desktop shows it after the last. With
 * pixels the step draws into the writable page and presents it, and a scroll moves the page's
 * pixels at once. A window starts with lists; a desktop that refuses the first list (an older one)
 * puts it in pixels for its life, and the window is drawn again whole. A list the desktop did not
 * take leaves the step's damage and scrolls for the next step. Only in pixels does the writable
 * page hold the whole image. The desktop's expose event, posted when it lost the image, damages the
 * whole window and does not reach the root. kit_window_draw_mode puts the window in KIT_DRAW_LISTS
 * or KIT_DRAW_PIXELS and redraws it whole: a seam for tests and for comparing the two. A window opens
 * without images (gui_open_drawable), so gui_pixels is NULL until its first step in pixels, which asks
 * the desktop for them.
 *
 * kit_window_overlay puts overlay, owned by owner, on the layer drawn after the root, where no
 * sibling can paint over it; a null overlay takes owner's off. One overlay shows at a time.
 * kit_window_modal puts modal, owned by owner, over the window until a null modal takes owner's off.
 * It is placed over the whole image (again after a resize), drawn after the root and before the
 * overlay, and gets every motion, button, key, char, wheel and menu event, which the root then never
 * sees; timer and theme events reach the root and then the modal object. A modal object that is
 * destroyed while up, or when its window closes (kit_window_close destroys it), takes itself off.
 * kit_window_gui gives the LIBGUI window for calls LIBKIT does not wrap: in pixels its writable page
 * holds the image last drawn. */
/* Makes the window's resizes through resizer in place of gui_resize, which a null resizer restores:
 * a seam for tests that need a resize to fail on demand, such as with KERR_BUSY. */
typedef int32_t (*KitResizer)(GuiWindow *w, int32_t width, int32_t height);
void kit_window_resizer(KitWindow *kw, KitResizer resizer);
/* Sends the window's draw lists through drawer in place of gui_draw, which a null drawer restores: a
 * seam for tests that need a list refused or failed on demand, or run where they can read it. */
typedef int32_t (*KitDrawer)(GuiWindow *w, const uint32_t *words, int32_t count, bool continues);
void kit_window_drawer(KitWindow *kw, KitDrawer drawer);
KitWindow *kit_window_open(const char *title, int32_t w, int32_t h, int32_t min_w, int32_t min_h);
/* The KERR that the last kit_window_open failed with, KERR_NO_SPACE when the desktop has no room for a
 * window or memory ran out, or 0 when it opened its window. */
int32_t kit_window_open_status(void);
void kit_window_root(KitWindow *kw, KitObject *root);
int32_t kit_window_step(KitWindow *kw);
/* Whether a step is owed: a resize to make again, damage, scrolls or presents the last step left, which
 * the next kit_window_step tries again. A program that blocks for its input steps again soon instead. */
bool kit_window_owed(const KitWindow *kw);
int32_t kit_window_input(KitWindow *kw, uint32_t word);
int32_t kit_window_inputs(KitWindow *kw, const uint32_t *words, int32_t count);
void kit_window_damage(KitWindow *kw, KitRect r);
void kit_window_scoped(KitWindow *kw);
void kit_damage(KitRect r);
void kit_window_scroll(KitWindow *kw, KitRect r, int32_t dy);
enum { KIT_DRAW_UNKNOWN = 0, KIT_DRAW_LISTS = 1, KIT_DRAW_PIXELS = 2 };
void kit_window_draw_mode(KitWindow *kw, int32_t mode);
void kit_scroll(KitRect r, int32_t dy);
void kit_window_overlay(KitWindow *kw, KitObject *owner, KitObject *overlay);
void kit_window_modal(KitWindow *kw, KitObject *owner, KitObject *modal);
const struct KitTheme *kit_window_theme(KitWindow *kw);
GuiWindow *kit_window_gui(KitWindow *kw);
void kit_window_close(KitWindow *kw);

/* Dialogs, also built in: "Dialog" and "FileDialog" (the body of the file dialog). kit_dialog_open
 * makes a bevelled panel with a title bar, content and an OK and a Cancel button, centred within
 * the window's current size, and puts it up as the window's modal object (kit_window_modal), so it
 * captures all input to the window until it closes. The dialog owns content and destroys it with
 * itself, also when it returns null; a null ok or cancel leaves out that button. The caller then
 * sets notify, owner and command on the returned object. The panel is the content's measured size
 * and a margin of 8 around it, kept 4 pixels within the window; the buttons are in a row at the
 * bottom edge, right aligned, Cancel outermost, each 24 high and at least 72 wide, 8 apart. Mouse
 * events go to the content or a button under the pointer, key and char events to the content. Escape
 * closes the dialog with KIT_CLOSED, as does Cancel. OK, and Enter when the content does not take
 * it, closes with KIT_ACTIVATED. A dialog whose content answers KIT_PROP_ENABLED (when it does not,
 * OK is enabled) enables OK only when that is 1. KIT_PROP_TEXT is the content's. A closing dialog
 * takes itself off the window before the notification, which is the last thing it does, so the
 * owner may destroy it there or later; it must do so, as only a dialog still up when its window
 * closes is destroyed with it. kit_dialog_panel gives the panel's area.
 *
 * kit_file_dialog is a dialog whose content is a path field over a list of the folder's entries
 * from DirList, folders first and each group in directory order, each with KIT_ICON_FOLDER or
 * KIT_ICON_FILE, led by ".." except at "/" and in a path that names no folder. A press on an entry
 * puts its full path in the field; a double click or Enter on a folder enters it (".." goes up) and
 * on a file takes it. The field edits the path, which lists the folder it names, or the folder
 * that holds the file it names. OK delivers the field's text, at most 127 bytes, through
 * kit_get(dialog, KIT_PROP_TEXT). It is enabled when the path names a folder or a file, and in a
 * save dialog also when it names a new file in a folder. A path that names nothing, in an open
 * dialog, lists nothing, leaves the field editable and disables OK until a valid path is typed. */
KitObject *kit_dialog_open(KitWindow *kw, const char *title, KitObject *content, const char *ok, const char *cancel);
KitRect kit_dialog_panel(KitObject *dialog);
KitObject *kit_file_dialog(KitWindow *kw, const char *title, const char *start_path, bool save, KitNotify notify,
                           void *owner, int32_t command);

/* Popup, also built in: a menu inside the window, as a right press opens. kit_popup_open copies up to
 * KIT_POPUP_MAX items and shows them with their corner at x, y, or further in where they would leave the
 * window, as its modal object. An item with no label is a rule. A press or a release on an item, or Up,
 * Down and Enter, closes the menu with KIT_ACTIVATED and the item's command. Escape, or a press beside
 * it, closes it with KIT_CLOSED. The notification is the last thing it does, so the owner may destroy it
 * there or later, and must, as with a dialog. */
#define KIT_POPUP_MAX 16

typedef struct {
    const char *label;
    uint32_t icon; /* or KIT_ICON_NONE */
    int32_t command;
    bool disabled;
} KitPopupItem;

KitObject *kit_popup_open(KitWindow *kw, const KitPopupItem *items, int32_t count, int32_t x, int32_t y,
                          KitNotify notify, void *owner);

/* Menus. The desktop draws the focused window's menus in its top bar (gui.v1 type 15) and posts the
 * command of an item the user chooses, which reaches the root as KIT_EV_MENU. kit_menu_begin starts
 * a tree whose bar begins with app_name in bold (none for a null or empty name); then each
 * kit_menu_title starts a menu, & before a letter marking its Alt letter, and kit_menu_item and
 * kit_menu_separator add to the last menu. An item before any title, or past the 128th record, is
 * left out; labels keep 23 bytes and keys 11. key is the shortcut's label, shown only: the program
 * still handles the key itself. Commands are 24-bit. kit_menu_send gives the tree to the window,
 * which sends it and keeps it until the next tree or the window closes; with a null window it frees
 * the tree. It returns 0 or a negative KERR. kit_menu_enable enables or disables the window's items
 * with command and, when that changes one, sends the tree again. */
#define KIT_MENU_DISABLED 1u
#define KIT_MENU_CHECKED 2u

typedef struct KitMenu KitMenu;

KitMenu *kit_menu_begin(const char *app_name);
void kit_menu_title(KitMenu *m, const char *label);
void kit_menu_item(KitMenu *m, const char *label, const char *key, int32_t command, uint32_t flags);
void kit_menu_separator(KitMenu *m);
int32_t kit_menu_send(KitWindow *kw, KitMenu *m);
void kit_menu_enable(KitWindow *kw, int32_t command, bool on);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
