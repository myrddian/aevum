/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_LIBKIT_H
#define CONS32_LIBKIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cons32_gui.h>

/* LIBKIT: GUI objects in the COM manner. An object's first field points to its class table, and
 * every call goes through that table, so a host does not know what class it holds. */

typedef struct {
    int32_t x, y, w, h;
} KitRect;

typedef struct {
    int32_t w, h;
} KitSize;

/* Theme roles. A canvas looks a role up in its theme and draws with the palette index it finds. */
enum {
    KIT_ROLE_INK = 0,
    KIT_ROLE_FACE = 1,
    KIT_ROLE_LIGHT = 2,
    KIT_ROLE_DARK = 3,
    KIT_ROLE_BAR = 4,
    KIT_ROLE_CHIP = 5,
    KIT_ROLE_PANE = 6,
    KIT_ROLE_PANE_INK = 7,
    KIT_ROLE_SELECT = 8,
    KIT_ROLE_SELECT_INK = 9,
    KIT_ROLE_STATUS = 10,
    KIT_ROLE_STATUS_INK = 11,
    KIT_ROLE_ERROR = 12,
    KIT_ROLE_GO = 13,
    KIT_ROLE_STOP = 14,
    KIT_ROLE_ACCENT = 15,
    KIT_ROLES = 16
};

/* icons holds icon_count bitmaps of KIT_ICON_SIZE squared palette indices, row by row. Index 0 is
 * transparent. */
#define KIT_ICON_SIZE 16
#define KIT_GLYPH_W 8
#define KIT_GLYPH_H 16

struct KitTheme {
    uint8_t role[KIT_ROLES];
    uint32_t stamp;
    const uint8_t *icons;
    uint32_t icon_count;
};

typedef struct KitWindow KitWindow;

/* One byte per pixel, stride bytes per row. clip is in canvas pixels and is further limited to the
 * stride by height area. window is the host whose image this is, or null for a canvas of the
 * program's own: an object reaches its window's overlay through it (kit_window_overlay). */
typedef struct {
    uint8_t *pixels;
    int32_t stride, height;
    KitRect clip;
    const struct KitTheme *theme;
    KitWindow *window;
} KitCanvas;

typedef enum {
    KIT_EV_MOTION,
    KIT_EV_BUTTON,
    KIT_EV_KEY,
    KIT_EV_CHAR,
    KIT_EV_WHEEL,
    KIT_EV_MENU,
    KIT_EV_RESIZE,
    KIT_EV_THEME,
    KIT_EV_FOCUS,
    KIT_EV_TIMER
} KitEventKind;

/* Motion carries x and y. Button and key carry code and pressed, and a button also the pointer's x
 * and y. Wheel carries the pointer's x and y and in code a signed count of notches, +1 for each
 * notch up (towards the top) and -1 for each down. Char carries code. Menu carries the command in
 * code. Resize carries the new width in x and height in y. */
typedef struct {
    KitEventKind kind;
    int32_t x, y;
    uint32_t code;
    bool pressed;
} KitEvent;

#define KIT_VALUE_INT 1
#define KIT_VALUE_TEXT 2
#define KIT_VALUE_ICON 3

typedef struct {
    uint32_t type;
    int32_t number;
    const char *text;
} KitValue;

typedef struct KitObject KitObject;

/* Notifications from an object to its owner. */
#define KIT_CLICKED 1
#define KIT_SELECTED 2
#define KIT_CHANGED 3
#define KIT_ACTIVATED 4
#define KIT_CLOSED 5

typedef void (*KitNotify)(KitObject *object, uint32_t what, int32_t command, void *owner);

#define KIT_OBJECT_V1 1

/* Every entry but version, name and size may be null. A missing get or set returns KIT_NO_PROPERTY. */
typedef struct {
    uint32_t version;
    const char *name;
    uint32_t size; /* bytes of the instance, which embeds KitObject first */
    void (*init)(KitObject *self);
    void (*destroy)(KitObject *self);
    void (*measure)(KitObject *self, KitSize *wanted);
    void (*place)(KitObject *self, KitRect area);
    void (*draw)(KitObject *self, KitCanvas *canvas);
    bool (*event)(KitObject *self, const KitEvent *event);
    int32_t (*get)(KitObject *self, uint32_t property, KitValue *out);
    int32_t (*set)(KitObject *self, uint32_t property, const KitValue *value);
} KitClassTable;

#define KIT_NO_PROPERTY (-1)

/* Property numbers shared by the classes. A class answers the ones that mean something to it. */
#define KIT_PROP_VERTICAL 1 /* number: 1 for a column or stacked children, 0 for a row */
#define KIT_PROP_TEXT 2     /* text */
#define KIT_PROP_ICON 3     /* number: icon in the atlas */
#define KIT_PROP_ENABLED 4  /* number: 0 or 1 */
#define KIT_PROP_CHECKED 5  /* number: 0 or 1 */
#define KIT_PROP_SELECTED 6 /* number: index of the selected item */
#define KIT_PROP_VALUE 7    /* number */
#define KIT_PROP_RANGE 8    /* number: the largest value */

struct KitObject {
    const KitClassTable *table;
    KitRect area;
    KitNotify notify;
    void *owner;
    int32_t command;
    uint32_t flags;
};

#define KIT_MAX_CLASSES 48

/* Registry. kit_register returns false for a bad table, a duplicate name or a full registry. */
bool kit_register(const KitClassTable *table);
KitObject *kit_create(const char *class_name, KitNotify notify, void *owner, int32_t command);
void kit_destroy(KitObject *object);

/* Calls through the table. kit_place records the area first. A null object is ignored. */
void kit_measure(KitObject *object, KitSize *wanted);
void kit_place(KitObject *object, KitRect area);
void kit_draw(KitObject *object, KitCanvas *canvas);
bool kit_event(KitObject *object, const KitEvent *event);
int32_t kit_get(KitObject *object, uint32_t property, KitValue *out);
int32_t kit_set(KitObject *object, uint32_t property, const KitValue *value);
void kit_notify(KitObject *object, uint32_t what);

/* Built-in classes, available to kit_create without kit_register: "Stack", "Split" and "Tabs" (the controls follow). A
 * container owns its children and destroys them with itself. It forwards motion, button and wheel
 * events to the child under the event's own x and y (a pressed child keeps the motion and the
 * release until the button is up) and key, char and menu events to the child last pressed on, or
 * else the first. When the pointer moves off a child, onto another or out of the container, the
 * child it left gets that motion too, with the pointer outside its area, so that it can drop its
 * hover state. Timer, theme and focus events reach every child.
 *
 * Stack: children in a row, or in a column with KIT_PROP_VERTICAL. A fixed size above 0 is in
 * pixels; 0 shares what is left equally. Split: two children, a 4 pixel divider and permille of
 * the rest for the first child, kept when the split is placed again. vertical puts the children
 * one above the other. Each side keeps 48 pixels; the divider drags. Tabs: a strip over one child
 * per tab; KIT_SELECTED and KIT_CLOSED reach the owner with the tab index as the command. A close
 * box only notifies; the owner calls kit_tabs_remove, which destroys that tab's child. Removing the
 * selected tab selects the one that takes its index (the last, if it was last) and notifies
 * KIT_SELECTED; removing any other tab, or the only one, does not notify. The first tab added to an
 * empty Tabs is selected without a notification. */
void kit_stack_add(KitObject *stack, KitObject *child, int32_t fixed);
void kit_split_set(KitObject *split, KitObject *a, KitObject *b, bool vertical, int32_t permille);
int32_t kit_tabs_add(KitObject *tabs, const char *label, KitObject *child, bool closable);
void kit_tabs_select(KitObject *tabs, int32_t index);
void kit_tabs_remove(KitObject *tabs, int32_t index);

/* Controls, also built in: "Label", "Button", "IconBar", "Tooltip", "ScrollBar" and "StatusLine".
 * Label and Button take KIT_PROP_TEXT, Button also KIT_PROP_ENABLED, and a Button notifies
 * KIT_CLICKED when released over itself. Button, IconBar and ScrollBar test the pointer against
 * the x and y of the event they get, never against a remembered position.
 *
 * IconBar: 24 by 22 buttons holding 16 by 16 icons, and separators. kit_iconbar_add returns the
 * item's index, or -1 if the bar is full. A click on an enabled button notifies KIT_CLICKED with
 * the item's command. The pointer reaching a button notifies KIT_CHANGED with its command, and
 * leaving it KIT_CHANGED with KIT_NO_COMMAND, so that the owner can describe the command in the
 * status line. The bar shows its Tooltip (tip) after two KIT_EV_TIMER events of 250 ms each
 * without the pointer moving to another button, at the pointer limited only by the canvas. On a
 * window's canvas the tooltip goes on the window's overlay; on a canvas with no window the bar
 * draws it in its own draw pass.
 *
 * ScrollBar: KIT_PROP_RANGE is total << 16 | visible, KIT_PROP_VALUE the first visible line,
 * KIT_PROP_VERTICAL 1 (the default) or 0. The pointer's changes notify KIT_CHANGED; an owner's set
 * does not. A wheel event moves 3 lines a notch, up for a positive code.
 *
 * StatusLine: left text, and fields 0 to 2 packed against the right edge (2 outermost). */
#define KIT_NO_COMMAND (-1)

int32_t kit_iconbar_add(KitObject *bar, uint32_t icon, int32_t command, const char *tip);
void kit_iconbar_separator(KitObject *bar);
void kit_iconbar_enable(KitObject *bar, int32_t command, bool on);
void kit_status_text(KitObject *status, const char *left);
void kit_status_field(KitObject *status, int32_t i, const char *text);

/* Data views, also built in: "Tree", "List" and "TextField". KIT_PROP_SELECTED is the selected
 * node (Tree, by index from kit_tree_add) or item (List), or -1; setting it does not notify. The
 * row views are 16 pixel rows. A press on a row notifies KIT_SELECTED, with the node's command
 * (Tree) or the item's index (List). A second press on the same row with at most one KIT_EV_TIMER
 * tick (250 ms) since the first, or Enter, notifies KIT_ACTIVATED with the same command. A Tree
 * opens or shuts a node on its icon, and with Right and Left; kit_tree_add takes parent -1 for a
 * root, returns the node's index, or -1 when the tree holds 64 nodes or parent is not a node. A
 * List holds 128 items and shows a ScrollBar that it owns when they overflow. Up, Down, Home and
 * End (HID codes 82, 81, 74 and 77) move the selection and the wheel scrolls.
 *
 * TextField: KIT_PROP_TEXT holds up to 127 bytes. Characters arrive as KIT_EV_CHAR, Left, Right,
 * Home, End, Backspace and Delete (HID 80, 79, 74, 77, 42, 76) as KIT_EV_KEY. An edit notifies
 * KIT_CHANGED and Enter (40) KIT_ACTIVATED. */
int32_t kit_tree_add(KitObject *tree, int32_t parent, const char *label, uint32_t icon, int32_t command);
void kit_tree_expand(KitObject *tree, int32_t node, bool open);
void kit_list_clear(KitObject *list);
int32_t kit_list_add(KitObject *list, const char *text, uint32_t icon);

/* Canvas. Everything clips to canvas->clip. */
void kit_fill(KitCanvas *canvas, KitRect area, uint8_t role);
void kit_bevel(KitCanvas *canvas, KitRect area, bool raised);
void kit_text(KitCanvas *canvas, int32_t x, int32_t y, const char *text, uint8_t fg_role, uint8_t bg_role);
void kit_icon(KitCanvas *canvas, int32_t x, int32_t y, uint32_t icon, bool disabled);

/* Theme. kit_theme_load asks the desktop for its roles and stamp over gui.v1 (GUI_THEME_GET),
 * through w's service or, with a null w, the one it finds. The first load also reads the toolbar
 * icon atlas, /SYS/ICONS/TOOLBAR.ICN, which then stays loaded; without it icons is null and
 * icon_count 0. Returns 0 or a negative KERR, leaving out unchanged. Reload on KIT_EV_THEME. */
#define KIT_ICON_ATLAS "/SYS/ICONS/TOOLBAR.ICN"

enum {
    KIT_ICON_NEW = 0,
    KIT_ICON_OPEN = 1,
    KIT_ICON_SAVE = 2,
    KIT_ICON_CUT = 3,
    KIT_ICON_COPY = 4,
    KIT_ICON_PASTE = 5,
    KIT_ICON_UNDO = 6,
    KIT_ICON_FIND = 7,
    KIT_ICON_BUILD = 8,
    KIT_ICON_RUN = 9,
    KIT_ICON_SPLIT = 10,
    KIT_ICON_FOLDER = 11,
    KIT_ICON_FILE = 12,
    KIT_ICON_ARROW_UP = 13,
    KIT_ICON_ARROW_DOWN = 14,
    KIT_ICON_ARROW_LEFT = 15,
    KIT_ICON_ARROW_RIGHT = 16,
    KIT_ICON_GEAR = 17,
    KIT_ICON_CLOSE = 18,
    KIT_ICON_TREE_OPEN = 19,
    KIT_ICON_TREE_SHUT = 20,
    KIT_ICONS = 21
};

int32_t kit_theme_load(GuiWindow *w, struct KitTheme *out);

/* Decode a console event word. Buttons 6 and 7 are the wheel, a press and a release for each notch:
 * the press decodes to KIT_EV_WHEEL with code +1 (6, up) or -1 (7, down) and the release to
 * nothing. Returns false for that release and for a kind that the toolkit has no decoding for. A
 * button or wheel word carries no position: the window host adds the pointer's. */
bool kit_decode(uint32_t word, KitEvent *out);

/* Window host: a resizable LIBGUI window on DESKTOP (gui_open_kit) whose image a root object fills.
 * kit_window_open takes the window's title, its image size and its least size, loads the theme and
 * returns null on a failure. The window owns its root: kit_window_root destroys the previous one,
 * places the new one over the whole image and redraws, and kit_window_close destroys it with the
 * window. kit_window_step polls up to 16 event words and handles each as kit_window_input does,
 * sends the root a KIT_EV_TIMER every 250 ms of TimeMs, redraws what was damaged and presents it.
 * It returns 0 to go on, or a negative KERR once the window has closed; call it from the program's
 * loop with a short sleep between calls.
 *
 * kit_window_input handles one console event word, for programs that make their own: a resize
 * replaces the image (gui_resize) and places the root again, a theme change reloads the theme and
 * sends the root KIT_EV_THEME, a motion moves the pointer, and a button or wheel word goes to the
 * root at the pointer. Any event the root consumes, and every resize and theme change, damages the
 * whole window. Returns 0, or a negative KERR when the image could not be replaced; unless the size
 * was invalid the window then tries again at the next step.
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
 * made itself. kit_window_overlay puts overlay, owned by owner, on the layer drawn after the root,
 * where no sibling can paint over it; a null overlay takes owner's off. One overlay shows at a time.
 * kit_window_modal puts modal, owned by owner, over the window until a null modal takes owner's off.
 * It is placed over the whole image (again after a resize), drawn after the root and before the
 * overlay, and gets every motion, button, key, char, wheel and menu event, which the root then never
 * sees; timer and theme events reach the root and then the modal object. A modal object that is
 * destroyed while up, or when its window closes (kit_window_close destroys it), takes itself off.
 * kit_window_gui gives the LIBGUI window for calls LIBKIT does not wrap: its writable page holds the
 * image last drawn. */
/* Makes the window's resizes through resizer in place of gui_resize, which a null resizer restores:
 * a seam for tests that need a resize to fail on demand, such as with KERR_BUSY. */
typedef int32_t (*KitResizer)(GuiWindow *w, int32_t width, int32_t height);
void kit_window_resizer(KitWindow *kw, KitResizer resizer);
KitWindow *kit_window_open(const char *title, int32_t w, int32_t h, int32_t min_w, int32_t min_h);
void kit_window_root(KitWindow *kw, KitObject *root);
int32_t kit_window_step(KitWindow *kw);
int32_t kit_window_input(KitWindow *kw, uint32_t word);
int32_t kit_window_inputs(KitWindow *kw, const uint32_t *words, int32_t count);
void kit_window_damage(KitWindow *kw, KitRect r);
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
