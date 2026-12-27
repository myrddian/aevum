/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_LIBKIT_H
#define AEVUM_LIBKIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <aevum_gui.h>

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
    uint8_t text[16]; /* console colour i (a text attribute's nibble) to its palette index */
    bool has_text;    /* text is filled: the desktop's reply carried it */
    const uint8_t *icons;
    uint32_t icon_count;
    int32_t icon_surface; /* the desktop's stock surface of them, or 0 */
    int32_t icon_key;     /* the index it leaves out */
};

typedef struct KitWindow KitWindow;
struct DlList;

/* One byte per pixel, stride bytes per row. clip is in canvas pixels and is further limited to the
 * stride by height area. window is the host whose image this is, or null for a canvas of the
 * program's own: an object reaches its window's overlay through it (kit_window_overlay).
 *
 * With list null the canvas calls draw into pixels. With a list (system/drawlist/drawlist.h) they
 * record draw commands into it instead, and pixels is the page the list's PIXELS and KEYED read:
 * the calls only record, but kit_icon, when the theme has no icon_surface to record a SURFACE from,
 * fills its part of the page with KIT_CANVAS_KEY, draws its pixels there and records KEYED. Run over
 * a target that held what pixels would have held, the list draws what pixel mode would have, with one
 * exception: the page is read when the list runs, not when it is recorded, so where two PIXELS or KEYED
 * regions overlap with nothing recorded between them to cover the overlap, the earlier one shows the
 * later one's page, and pixel mode's image is not reproduced there. When a command does not fit, the
 * list overflows: overflow is set on every canvas recording into it, and nothing more is recorded into
 * it until it is reset (its count changed by its owner). LIBKIT follows one list at a time: recording
 * into another list in between forgets that the first was full. */
typedef struct {
    uint8_t *pixels;
    int32_t stride, height;
    KitRect clip;
    const struct KitTheme *theme;
    KitWindow *window;
    struct DlList *list;
    bool overflow;
} KitCanvas;

/* The page byte a KEYED command leaves out: a palette index no theme role or icon pixel uses. */
#define KIT_CANVAS_KEY 255u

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
    KIT_EV_TIMER,
    KIT_EV_CLOSE
} KitEventKind;

/* Motion carries x and y. Button and key carry code and pressed, and a button also the pointer's x
 * and y. Wheel carries the pointer's x and y and in code a signed count of notches, +1 for each
 * notch up (towards the top) and -1 for each down. Char carries code. Menu carries the command in
 * code. Resize carries the new width in x and height in y. Close, which has no payload, is the
 * desktop's close box asking the window to close. Focus has pressed set when the window gained the
 * keyboard and clear when it lost it, after which the releases of keys held down go elsewhere. */
typedef struct {
    KitEventKind kind;
    int32_t x, y;
    uint32_t code;
    bool pressed;
} KitEvent;

#define KIT_VALUE_INT 1
#define KIT_VALUE_TEXT 2
#define KIT_VALUE_ICON 3
#define KIT_VALUE_OBJECT 4

typedef struct KitObject KitObject;

typedef struct {
    uint32_t type;
    int32_t number;
    const char *text;
    KitObject *object;
} KitValue;

/* Notifications from an object to its owner. */
#define KIT_CLICKED 1
#define KIT_SELECTED 2
#define KIT_CHANGED 3
#define KIT_ACTIVATED 4
#define KIT_CLOSED 5
#define KIT_TOGGLED 6
#define KIT_HEADING 7
#define KIT_CONTEXT 8
#define KIT_DRAGGED 9

typedef void (*KitNotify)(KitObject *object, uint32_t what, int32_t command, void *owner);

#define KIT_OBJECT_V2 2

/* Interfaces that kit_query knows by itself. */
#define KIT_IFACE_VIEW "view"
#define KIT_IFACE_PROPS "props"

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
    /* Last entry. Null means that kit_query answers from the table itself. */
    const void *(*query)(KitObject *self, const char *interface);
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
#define KIT_PROP_FOCUS 9    /* object, set only: the keys go to the child that is or holds it */
#define KIT_PROP_SMOOTH 10  /* number: 1 for text in the smooth font, set only (Button and TextField) */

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

/* The table of an interface of the object, whose first word is its version, or null. A class's query
 * gives the whole answer. Without one, KIT_IFACE_VIEW is the class table when it measures, places,
 * draws or takes events, and KIT_IFACE_PROPS is the class table when it gets or sets properties.
 * A null object or name gives null. */
const void *kit_query(KitObject *object, const char *interface);

/* Built-in classes, available to kit_create without kit_register: "Stack", "Split" and "Tabs" (the controls follow). A
 * container owns its children and destroys them with itself. It forwards motion, button and wheel
 * events to the child under the event's own x and y (a pressed child keeps the motion and the
 * release until the button is up) and key, char and menu events to the child last pressed on, or
 * else the first. When the pointer moves off a child, onto another or out of the container, the
 * child it left gets that motion too, with the pointer outside its area, so that it can drop its
 * hover state. Timer, theme and focus events reach every child. Setting KIT_PROP_FOCUS on a
 * container gives its keys to the child that is value->object or holds it, as a press on that child
 * would, and returns KIT_NO_PROPERTY when no child does; a Tabs passes it to its selected page.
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

/* Table, also built in: rows of 18 pixels that the owner keeps, so there may be any number, each an icon
 * and a text for every column, in the smooth font. The table asks its owner's source for a row when it
 * draws or handles it; the texts need last only until the next call. depth indents a row by icons and
 * twist gives it an open or shut icon, or room for one with tree, so that a table is also a tree whose
 * rows the owner adds and takes away. kit_table_rows gives the source and the number of rows, keeps the
 * selection where it can, and is called again when they change. Without kit_table_columns there is one
 * column and no headings; a column of width 0 takes what the others leave. kit_table_sorted puts an arrow
 * beside a heading, and kit_table_mark, with a row or -1, shows where a drag would drop.
 * KIT_PROP_SELECTED is the row or -1, and KIT_PROP_ENABLED whether the table has the keys, which its
 * selection's colour shows. It notifies, with the row as the command, KIT_SELECTED, KIT_ACTIVATED (a
 * double click or Enter), KIT_TOGGLED for a press on the open or shut icon, KIT_CONTEXT for a right
 * press, which selects first and has -1 beside the rows, and KIT_DRAGGED once when the pointer moves
 * with the left button down: the owner then follows the pointer itself, with kit_table_row_at, which is
 * -1 beside the rows. KIT_HEADING has the column. */
#define KIT_TABLE_COLUMNS 4
#define KIT_ICON_NONE 0xFFFFFFFFu
enum { KIT_TWIST_NONE = 0, KIT_TWIST_SHUT = 1, KIT_TWIST_OPEN = 2 };

typedef struct {
    const char *cell[KIT_TABLE_COLUMNS];
    uint32_t icon;
    int32_t depth, twist;
    bool tree, dim;
} KitTableRow;

typedef struct {
    const char *title;
    int32_t width;
    bool right; /* the cells' text ends at the column's right edge */
} KitTableColumn;

typedef void (*KitTableSource)(void *owner, int32_t row, KitTableRow *out);
void kit_table_rows(KitObject *table, KitTableSource source, int32_t count);
void kit_table_columns(KitObject *table, const KitTableColumn *columns, int32_t count);
void kit_table_sorted(KitObject *table, int32_t column, bool descending);
void kit_table_mark(KitObject *table, int32_t row);
int32_t kit_table_row_at(KitObject *table, int32_t x, int32_t y);
/* Where the table shows row, or an empty area: what to damage when only that row changed. */
KitRect kit_table_row_area(KitObject *table, int32_t row);

/* Canvas. Everything clips to canvas->clip. */
void kit_fill(KitCanvas *canvas, KitRect area, uint8_t role);
/* As kit_fill, in a palette index rather than a role: for content with colours of its own. */
void kit_fill_color(KitCanvas *canvas, KitRect area, uint8_t color);
void kit_bevel(KitCanvas *canvas, KitRect area, bool raised);
void kit_text(KitCanvas *canvas, int32_t x, int32_t y, const char *text, uint8_t fg_role, uint8_t bg_role);
/* count glyphs of text at x, y in palette indices fg and bg, not roles, so a terminal can draw any
 * console colour. Recording, smooth selects the smooth font; in pixel mode it draws Classic. It clips
 * as kit_text does. */
void kit_text_styled(KitCanvas *canvas, int32_t x, int32_t y, const char *text, int32_t count, uint8_t fg, uint8_t bg,
                     bool smooth);
void kit_icon(KitCanvas *canvas, int32_t x, int32_t y, uint32_t icon, bool disabled);
/* A line one pixel wide with both its ends, a shape that fills area, and a filled triangle, in a role's
 * colour. Points and corners are within 16 bits, signed, and a shape has sides of at most 2047. */
typedef enum { KIT_SHAPE_FRAME, KIT_SHAPE_ELLIPSE, KIT_SHAPE_DISC, KIT_SHAPES } KitShape;
void kit_line(KitCanvas *canvas, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t role);
void kit_shape(KitCanvas *canvas, KitShape shape, KitRect area, uint8_t role);
void kit_triangle(KitCanvas *canvas, const int32_t points[6], uint8_t role);
/* The rectangle source of a surface that gui_surface_load gave the canvas's window, with its corner at
 * x, y. Pixels equal to key are left out unless it is negative. Only the desktop has the surface's
 * pixels, so on a canvas of pixels this draws nothing and returns false. */
bool kit_surface(KitCanvas *canvas, int32_t surface, KitRect source, int32_t x, int32_t y, int32_t key);
/* For a class that wrote canvas->pixels in r itself: records r of the page as PIXELS, or as KEYED
 * when keyed, after the class filled r in the page with KIT_CANVAS_KEY wherever it drew nothing.
 * It clips to canvas->clip. With a null list it does nothing. */
void kit_canvas_pixels(KitCanvas *canvas, KitRect r, bool keyed);

/* Theme. kit_theme_load asks the desktop for its roles and stamp over gui.v1 (GUI_THEME_GET),
 * through w's service or, with a null w, the one it finds. The first load through a window also asks
 * for the desktop's stock surface of toolbar icons, which icon_surface names. Where there is none it
 * reads the atlas, /SYS/ICONS/TOOLBAR.ICN, which icons then points to; without either icon_count is 0.
 * With icon_surface icons is null, and LIBKIT reads the atlas if it comes to draw one into pixels.
 * Returns 0 or a negative KERR, leaving out unchanged. Reload on KIT_EV_THEME. */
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
    KIT_ICON_TRASH = 21,
    KIT_ICONS = 22
};

int32_t kit_theme_load(GuiWindow *w, struct KitTheme *out);

/* Decodes a GUI_THEME_GET reply of size bytes into out: the roles and stamp, and when size covers
 * it the console colour map, which sets has_text (otherwise it is cleared). Leaves the icons alone.
 * KERR_INVALID for a short reply. */
int32_t kit_theme_parse(const uint8_t *data, int32_t size, struct KitTheme *out);

/* Decode a console event word. Buttons 6 and 7 are the wheel, a press and a release for each notch:
 * the press decodes to KIT_EV_WHEEL with code +1 (6, up) or -1 (7, down) and the release to
 * nothing. Returns false for that release and for a kind that the toolkit has no decoding for. A
 * button or wheel word carries no position: the window host adds the pointer's. */
bool kit_decode(uint32_t word, KitEvent *out);

/* The window host, dialogs and menus. */
#include "kit_window.h"

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
