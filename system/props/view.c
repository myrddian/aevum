/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "props.h"

#define MARGIN 16
#define VALUE_X 104
#define NAME_Y 45
#define FIELD_H 20
#define WELL_W 72
#define WELL_H 64
#define ICON_LABEL_Y 96
#define TRAY_Y 116
#define TRAY_H 56
#define TILE_W 56
#define TILE_H 48
#define TILE_STEP 60
#define RULE_Y 187
#define ROWS_Y 202
#define ROW_H 24
#define FOOT 40 /* from the buttons' top to the window's foot */
#define FOOT_RULE 61
#define BUTTON_W 72
#define BUTTON_H 24
#define TILES 7
#define NAME_MAX 40
#define KEY_RETURN 40u
#define KEY_ESCAPE 41u
#define KEY_ENTER 88u /* the keypad's */

static const char *const icon_names[DESKTOP_ICONS] = DESKTOP_ICON_NAMES;

/* The pictures the row offers: all but the blank page. */
static int32_t tile_picture(int32_t tile)
{
    return tile < DESKTOP_ICON_BLANK ? tile : tile + 1;
}

static int32_t picture_of(const char *icon)
{
    for (int32_t i = 0; i < DESKTOP_ICONS; i++) {
        if (strcmp(icon_names[i], icon) == 0) {
            return i;
        }
    }
    return DESKTOP_ICON_BLANK;
}

static KitRect tray(const PropsView *v)
{
    return (KitRect){MARGIN, TRAY_Y, v->base.area.w - 2 * MARGIN, TRAY_H};
}

static KitRect tile_area(int32_t tile)
{
    return (KitRect){MARGIN + 4 + tile * TILE_STEP, TRAY_Y + 3, TILE_W, TILE_H + 2};
}

static bool inside(KitRect a, int32_t x, int32_t y)
{
    return x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h;
}

/* Whether the desktop would write the name: 1 to 40 printable ASCII characters. */
static bool name_valid(const char *name)
{
    int32_t n = 0;

    while (name[n] >= 32 && name[n] <= 126) {
        n++;
    }
    return n > 0 && n <= NAME_MAX && name[n] == '\0';
}

const char *props_view_name(const PropsView *v)
{
    KitValue value = {KIT_VALUE_TEXT, 0, "", 0};

    kit_get(v->name, KIT_PROP_TEXT, &value);
    return value.text;
}

bool props_view_edited(const PropsView *v)
{
    return v->shown->editable &&
           (strcmp(props_view_name(v), v->shown->name) != 0 || strcmp(v->icon, v->shown->icon) != 0);
}

/* Drawing. Every text is in the smooth font. */

static void text(KitCanvas *canvas, int32_t x, int32_t y, const char *s, uint8_t ink, uint8_t paper)
{
    kit_text_styled(canvas, x, y, s, (int32_t)strlen(s), canvas->theme->role[ink], canvas->theme->role[paper], true);
}

static void label(KitCanvas *canvas, int32_t x, int32_t y, const char *s)
{
    text(canvas, x, y, s, KIT_ROLE_INK, KIT_ROLE_BAR);
}

static void picture(const PropsView *v, KitCanvas *canvas, int32_t i, int32_t x, int32_t y)
{
    if (v->pictures > 0) {
        kit_surface(canvas, v->pictures, (KitRect){i * TILE_W, 0, TILE_W, TILE_H}, x, y, v->key);
    }
}

static void rule(KitCanvas *canvas, int32_t y, int32_t w)
{
    kit_fill(canvas, (KitRect){MARGIN, y, w, 1}, KIT_ROLE_DARK);
    kit_fill(canvas, (KitRect){MARGIN, y + 1, w, 1}, KIT_ROLE_LIGHT);
}

/* The row of pictures, or why there is none. */
static void draw_tray(const PropsView *v, KitCanvas *canvas)
{
    KitRect a = tray(v);
    int32_t chosen = picture_of(v->icon);

    kit_bevel(canvas, a, false);
    if (!v->shown->editable) {
        int32_t y = a.y + (a.h - KIT_GLYPH_H) / 2;
        bool broken = v->shown->error[0] != '\0';
        const char *why = broken ? "This object is broken: " : "Its name and picture cannot be changed here";
        text(canvas, a.x + 12, y, why, KIT_ROLE_INK, KIT_ROLE_FACE);
        if (broken) {
            text(canvas, a.x + 12 + (int32_t)strlen(why) * KIT_GLYPH_W, y, v->shown->error, KIT_ROLE_INK,
                 KIT_ROLE_FACE);
        }
        return;
    }
    for (int32_t i = 0; i < TILES; i++) {
        KitRect t = tile_area(i);
        if (tile_picture(i) == chosen) {
            kit_shape(canvas, KIT_SHAPE_FRAME, t, KIT_ROLE_INK);
        }
        picture(v, canvas, tile_picture(i), t.x, t.y + 1);
    }
}

static void draw_row(const PropsView *v, KitCanvas *canvas, int32_t y, const char *name, const char *value)
{
    int32_t room = (v->base.area.w - VALUE_X - MARGIN) / KIT_GLYPH_W;
    int32_t n = (int32_t)strlen(value);

    label(canvas, MARGIN, y, name);
    if (n > room && room > 3) {
        /* The end of a long path says more than its start. */
        label(canvas, VALUE_X, y, "...");
        label(canvas, VALUE_X + 3 * KIT_GLYPH_W, y, value + n - (room - 3));
    } else {
        label(canvas, VALUE_X, y, value);
    }
}

static const char *kind_name(const DesktopEntry *e)
{
    static const char *const names[][2] = {
        {"program", "Program"}, {"console", "Console program"}, {"listener", "Lisp Listener"}, {"folder", "Folder"},
        {"document", "Document"}, {"sprite", "Sprite"}, {"shadow", "Shadow"}};

    for (uint32_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(names[i][0], e->kind) == 0) {
            return names[i][1];
        }
    }
    return "Unknown";
}

static void draw_rows(const PropsView *v, KitCanvas *canvas)
{
    const DesktopEntry *e = v->shown;
    bool shadow = strcmp(e->kind, "shadow") == 0;
    int32_t room = v->base.area.h - FOOT_RULE - ROWS_Y;
    int32_t step = shadow && room < 5 * ROW_H ? room / 5 : ROW_H;
    int32_t y = ROWS_Y;

    draw_row(v, canvas, y, "Kind", kind_name(e));
    if (shadow) {
        draw_row(v, canvas, y += step, "Points to", e->points[0] ? e->points : e->target);
    }
    draw_row(v, canvas, y += step, "Opens", shadow && !e->points[0] ? "Nothing" : e->target);
    draw_row(v, canvas, y += step, "ID", e->id[0] ? e->id : "None");
    draw_row(v, canvas, y += step, "File", e->path);
}

static void view_draw(KitObject *self, KitCanvas *canvas)
{
    PropsView *v = (PropsView *)self;
    KitRect a = self->area;

    kit_fill(canvas, a, KIT_ROLE_BAR);
    kit_bevel(canvas, (KitRect){MARGIN, MARGIN, WELL_W, WELL_H}, false);
    picture(v, canvas, picture_of(v->icon), MARGIN + (WELL_W - TILE_W) / 2, MARGIN + (WELL_H - TILE_H) / 2);
    label(canvas, VALUE_X, 20, "Name");
    if (v->shown->editable) {
        kit_draw(v->name, canvas);
    } else {
        label(canvas, VALUE_X, NAME_Y + 2, v->shown->name);
    }
    label(canvas, MARGIN, ICON_LABEL_Y, "Icon");
    if (v->message) {
        label(canvas, VALUE_X, ICON_LABEL_Y, v->message);
    }
    draw_tray(v, canvas);
    rule(canvas, RULE_Y, a.w - 2 * MARGIN);
    draw_rows(v, canvas);
    rule(canvas, a.h - FOOT_RULE, a.w - 2 * MARGIN);
    kit_draw(v->open, canvas);
    kit_draw(v->cancel, canvas);
    kit_draw(v->save, canvas);
}

static void view_place(KitObject *self, KitRect a)
{
    PropsView *v = (PropsView *)self;
    int32_t y = a.h - FOOT;

    kit_place(v->name, (KitRect){VALUE_X, NAME_Y, a.w - VALUE_X - MARGIN, FIELD_H});
    kit_place(v->open, (KitRect){MARGIN, y, BUTTON_W, BUTTON_H});
    kit_place(v->save, (KitRect){a.w - MARGIN - BUTTON_W, y, BUTTON_W, BUTTON_H});
    kit_place(v->cancel, (KitRect){a.w - 2 * MARGIN - 2 * BUTTON_W, y, BUTTON_W, BUTTON_H});
}

/* Changes. Each marks what it changed for the window's next step, so typing draws only the field. */

static void mark(PropsView *v, KitRect r)
{
    kit_window_damage(v->window, r);
}

void props_view_message(PropsView *v, const char *message)
{
    if (message != v->message) {
        v->message = message;
        mark(v, (KitRect){VALUE_X, ICON_LABEL_Y, v->base.area.w - VALUE_X, KIT_GLYPH_H});
    }
}

static void enable(PropsView *v, KitObject *button, bool on)
{
    KitValue value = {KIT_VALUE_INT, 0, 0, 0};

    kit_get(button, KIT_PROP_ENABLED, &value);
    if ((value.number != 0) != on) {
        value.number = on;
        kit_set(button, KIT_PROP_ENABLED, &value);
        mark(v, button->area);
    }
}

void props_view_enable(PropsView *v)
{
    bool valid = !v->shown->editable || name_valid(props_view_name(v));

    if (!v->locked) {
        props_view_message(v, valid ? 0 : "The name needs 1 to 40 plain characters");
    }
    enable(v, v->save, !v->locked && valid && props_view_edited(v));
    enable(v, v->open, !v->gone && v->shown->error[0] == '\0');
}

static void choose(PropsView *v, int32_t tile)
{
    const char *icon = icon_names[tile_picture(tile)];

    if (strcmp(icon, v->icon) != 0) {
        strcpy(v->icon, icon);
        mark(v, tray(v));
        mark(v, (KitRect){MARGIN, MARGIN, WELL_W, WELL_H});
        props_view_enable(v);
    }
}

void props_view_take(PropsView *v)
{
    KitValue value = {KIT_VALUE_TEXT, 0, v->shown->name, 0};

    strcpy(v->icon, v->shown->icon);
    kit_set(v->name, KIT_PROP_TEXT, &value);
    v->locked = false;
    v->message = 0;
    mark(v, v->base.area);
    props_view_enable(v);
}

/* Input. A press goes to the control under it, which then has the pointer until the release. */

static bool pointer(PropsView *v, const KitEvent *e)
{
    KitObject *controls[4] = {v->shown->editable ? v->name : 0, v->open, v->cancel, v->save};
    bool pressed = e->kind == KIT_EV_BUTTON && e->pressed;

    if (pressed && e->code != 1) {
        return false;
    }
    for (int32_t i = 0; i < 4 && pressed; i++) {
        if (controls[i] && inside(controls[i]->area, e->x, e->y)) {
            v->grab = controls[i];
        }
    }
    for (int32_t i = 0; i < TILES && pressed && v->shown->editable && !v->gone; i++) {
        if (inside(tile_area(i), e->x, e->y)) {
            choose(v, i);
            return true;
        }
    }
    if (!v->grab) {
        return pressed;
    }
    bool used = kit_event(v->grab, e);
    mark(v, v->grab->area);
    if (e->kind == KIT_EV_BUTTON && !e->pressed) {
        v->grab = 0;
    }
    return used;
}

static bool view_event(KitObject *self, const KitEvent *e)
{
    PropsView *v = (PropsView *)self;
    bool used = false;

    if (e->kind == KIT_EV_MOTION || e->kind == KIT_EV_BUTTON) {
        used = pointer(v, e);
    } else if (e->kind == KIT_EV_KEY && e->pressed && e->code == KEY_ESCAPE) {
        v->act = PROPS_CANCEL;
        used = true;
    } else if (e->kind == KIT_EV_KEY && e->pressed && (e->code == KEY_RETURN || e->code == KEY_ENTER)) {
        KitValue on = {KIT_VALUE_INT, 0, 0, 0};
        kit_get(v->save, KIT_PROP_ENABLED, &on);
        v->act = on.number ? PROPS_SAVE : v->act;
        used = true;
    } else if ((e->kind == KIT_EV_KEY || e->kind == KIT_EV_CHAR) && v->shown->editable && !v->gone) {
        used = kit_event(v->name, e);
        mark(v, v->name->area);
    }
    if (used) {
        kit_window_scoped(v->window);
    }
    return used;
}

static void view_destroy(KitObject *self)
{
    PropsView *v = (PropsView *)self;

    kit_destroy(v->name);
    kit_destroy(v->open);
    kit_destroy(v->cancel);
    kit_destroy(v->save);
}

static const KitClassTable view_class = {KIT_OBJECT_V1, "PropsView", sizeof(PropsView), 0, view_destroy, 0,
                                         view_place,    view_draw,   view_event,        0, 0};

static void notified(KitObject *object, uint32_t what, int32_t command, void *owner)
{
    PropsView *v = owner;

    (void)object;
    if (what == KIT_CLICKED) {
        v->act = (PropsAct)command;
    } else if (what == KIT_CHANGED) {
        props_view_enable(v);
    }
}

static KitObject *control(PropsView *v, const char *class_name, const char *s, PropsAct act)
{
    KitObject *object = kit_create(class_name, notified, v, act);
    KitValue value = {KIT_VALUE_TEXT, 0, s, 0};
    KitValue smooth = {KIT_VALUE_INT, 1, 0, 0};

    kit_set(object, KIT_PROP_TEXT, &value);
    kit_set(object, KIT_PROP_SMOOTH, &smooth);
    return object;
}

PropsView *props_view(const DesktopEntry *shown)
{
    kit_register(&view_class);
    PropsView *v = (PropsView *)kit_create("PropsView", 0, 0, 0);

    if (!v) {
        return 0;
    }
    v->shown = shown;
    v->name = control(v, "TextField", shown->name, PROPS_NONE);
    v->open = control(v, "Button", "Open", PROPS_OPEN);
    v->cancel = control(v, "Button", "Cancel", PROPS_CANCEL);
    v->save = control(v, "Button", "Save", PROPS_SAVE);
    return v->name && v->open && v->cancel && v->save ? v : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
