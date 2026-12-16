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

/* One byte per pixel, stride bytes per row. clip is in canvas pixels and is further limited to the
 * stride by height area. */
typedef struct {
    uint8_t *pixels;
    int32_t stride, height;
    KitRect clip;
    const struct KitTheme *theme;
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

/* Motion carries x and y. Button and key carry code and pressed. Char carries code. Menu carries
 * the command in code. Resize carries the new width in x and height in y. */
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

/* Decode a console event word. Returns false for a kind that the toolkit has no decoding for. */
bool kit_decode(uint32_t word, KitEvent *out);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
