/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <cons32.h>
#include <string.h>
#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* The controls on an in-memory canvas. Pointer events carry their own x and y, as a container
 * stamps them. */

#define CW 200
#define CH 120
#define BASE 10

static uint8_t pixels[CW * CH];
static uint8_t atlas[KIT_ICONS * KIT_ICON_SIZE * KIT_ICON_SIZE];
static struct KitTheme theme;

static KitCanvas canvas(void)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(BASE + i);
    }
    memset(pixels, 0, sizeof pixels);
    memset(atlas, 0, sizeof atlas);
    atlas[KIT_ICON_ARROW_UP * 256 + 4 * KIT_ICON_SIZE + 7] = 99;
    atlas[KIT_ICON_ARROW_DOWN * 256 + 10 * KIT_ICON_SIZE + 7] = 98;
    theme.icons = atlas;
    theme.icon_count = KIT_ICONS;
    KitCanvas c = {pixels, CW, CH, {0, 0, CW, CH}, &theme};
    return c;
}

static int count_in(uint8_t value, KitRect r)
{
    int n = 0;
    for (int32_t y = r.y; y < r.y + r.h; y++) {
        for (int32_t x = r.x; x < r.x + r.w; x++) {
            n += pixels[y * CW + x] == value;
        }
    }
    return n;
}

static uint8_t role(int which)
{
    return (uint8_t)(BASE + which);
}

static int clicks;
static int changes;
static int32_t last_click;
static int32_t last_change;

static void note(KitObject *o, uint32_t what, int32_t command, void *owner)
{
    (void)o;
    (void)owner;
    if (what == KIT_CLICKED) {
        clicks++;
        last_click = command;
    } else if (what == KIT_CHANGED) {
        changes++;
        last_change = command;
    }
}

static void reset_notes(void)
{
    clicks = 0;
    changes = 0;
    last_click = -99;
    last_change = -99;
}

static void send(KitObject *o, KitEventKind kind, int32_t x, int32_t y, bool pressed)
{
    KitEvent e = {kind, x, y, kind == KIT_EV_BUTTON ? 1u : 0u, pressed};
    kit_event(o, &e);
}

static void click_at(KitObject *o, int32_t x, int32_t y)
{
    send(o, KIT_EV_BUTTON, x, y, true);
    send(o, KIT_EV_BUTTON, x, y, false);
}

static KitObject *bar_of(void)
{
    KitObject *bar = kit_create("IconBar", note, 0, 0);
    kit_iconbar_add(bar, KIT_ICON_RUN, 5, "Run (F5)");
    kit_iconbar_separator(bar);
    kit_iconbar_add(bar, KIT_ICON_SAVE, 6, "Save (Ctrl+S)");
    kit_place(bar, (KitRect){0, 0, 100, 24});
    return bar;
}

static void check_iconbar_click(void)
{
    KitObject *bar = bar_of();
    reset_notes();
    send(bar, KIT_EV_MOTION, 10, 10, false);
    bool ok = changes == 1 && last_change == 5;
    click_at(bar, 10, 10);
    ok = ok && clicks == 1 && last_click == 5;
    /* The press and release carry their own position, whatever the motion said before them. */
    click_at(bar, 40, 10);
    ok = ok && clicks == 2 && last_click == 6;
    click_at(bar, 30, 10);
    ok = ok && clicks == 2;
    send(bar, KIT_EV_BUTTON, 10, 10, true);
    send(bar, KIT_EV_BUTTON, 40, 10, false);
    ok = ok && clicks == 2;
    send(bar, KIT_EV_MOTION, 80, 10, false);
    ok = ok && last_change == KIT_NO_COMMAND;
    kit_destroy(bar);
    report("iconbar_click", ok, "click, hover or stale position");
}

static void check_iconbar_disabled(void)
{
    KitObject *bar = bar_of();
    reset_notes();
    kit_iconbar_enable(bar, 5, false);
    click_at(bar, 10, 10);
    bool ok = clicks == 0;
    click_at(bar, 40, 10);
    ok = ok && clicks == 1 && last_click == 6;
    kit_iconbar_enable(bar, 5, true);
    click_at(bar, 10, 10);
    ok = ok && clicks == 2 && last_click == 5;
    kit_destroy(bar);
    report("iconbar_disabled", ok, "disabled button notified");
}

static void check_tooltip_delay(void)
{
    KitObject *bar = bar_of();
    KitCanvas c = canvas();
    KitEvent tick = {KIT_EV_TIMER, 0, 0, 0, false};
    KitRect below = {0, 24, CW, CH - 24};
    c.clip = (KitRect){0, 0, 100, 24};
    send(bar, KIT_EV_MOTION, 10, 10, false);
    kit_event(bar, &tick);
    kit_draw(bar, &c);
    bool ok = count_in(role(KIT_ROLE_CHIP), below) == 0;
    kit_event(bar, &tick);
    kit_draw(bar, &c);
    /* Shown below the pointer and past the bar's own clip, with text in ink on the chip. */
    ok = ok && count_in(role(KIT_ROLE_CHIP), below) > 0 && count_in(role(KIT_ROLE_INK), below) > 0;
    send(bar, KIT_EV_MOTION, 40, 10, false);
    c = canvas();
    kit_draw(bar, &c);
    ok = ok && count_in(role(KIT_ROLE_CHIP), below) == 0;
    kit_event(bar, &tick);
    kit_draw(bar, &c);
    ok = ok && count_in(role(KIT_ROLE_CHIP), below) == 0;
    kit_destroy(bar);
    report("tooltip_delay", ok, "tooltip before two ticks, or not shown after");
}

static KitObject *scroll_of(int32_t total, int32_t visible)
{
    KitObject *s = kit_create("ScrollBar", note, 0, 3);
    KitValue range = {KIT_VALUE_INT, total << 16 | visible, 0};
    kit_set(s, KIT_PROP_RANGE, &range);
    kit_place(s, (KitRect){0, 0, 16, 116});
    return s;
}

static int32_t value_of(KitObject *o)
{
    KitValue v = {0, -1, 0};
    kit_get(o, KIT_PROP_VALUE, &v);
    return v.number;
}

static void check_scrollbar_drag(void)
{
    KitObject *s = scroll_of(100, 20);
    reset_notes();
    send(s, KIT_EV_BUTTON, 8, 20, true);
    send(s, KIT_EV_MOTION, 8, 115, false);
    bool ok = value_of(s) == 80 && last_change == 3;
    send(s, KIT_EV_BUTTON, 8, 115, false);
    send(s, KIT_EV_MOTION, 8, 30, false);
    ok = ok && value_of(s) == 80;
    click_at(s, 8, 3);
    ok = ok && value_of(s) == 79;
    click_at(s, 8, 20);
    ok = ok && value_of(s) == 59;
    KitValue v = {KIT_VALUE_INT, 500, 0};
    kit_set(s, KIT_PROP_VALUE, &v);
    ok = ok && value_of(s) == 80;
    kit_destroy(s);
    report("scrollbar_drag", ok, "drag to the bottom, arrows or paging");
}

static void check_scrollbar_icons(void)
{
    KitObject *s = scroll_of(100, 20);
    KitCanvas c = canvas();
    kit_draw(s, &c);
    bool ok = pixels[4 * CW + 7] == 99 && pixels[(100 + 10) * CW + 7] == 98;
    ok = ok && count_in(role(KIT_ROLE_INK), (KitRect){0, 0, 16, 116}) == 0;
    kit_destroy(s);
    report("scrollbar_icons", ok, "arrow cells do not hold the atlas icons");
}

static void check_status_fields(void)
{
    KitObject *s = kit_create("StatusLine", 0, 0, 0);
    KitCanvas c = canvas();
    kit_place(s, (KitRect){0, 0, CW, 20});
    kit_status_text(s, "Ready");
    kit_status_field(s, 0, "Ln 1");
    kit_status_field(s, 2, "UTF-8");
    kit_draw(s, &c);
    bool ok = pixels[0] == role(KIT_ROLE_STATUS) && pixels[19 * CW + 199] == role(KIT_ROLE_STATUS);
    ok = ok && count_in(role(KIT_ROLE_STATUS_INK), (KitRect){0, 0, 44, 20}) > 0;
    ok = ok && count_in(role(KIT_ROLE_STATUS_INK), (KitRect){156, 0, 40, 20}) > 0;
    ok = ok && count_in(role(KIT_ROLE_STATUS_INK), (KitRect){110, 0, 40, 20}) > 0;
    ok = ok && count_in(role(KIT_ROLE_FACE), (KitRect){0, 0, CW, 20}) == 0;
    KitValue v = {0, 0, 0};
    ok = ok && kit_get(s, KIT_PROP_TEXT, &v) == 0 && strcmp(v.text, "Ready") == 0;
    kit_destroy(s);
    report("status_fields", ok, "status colours or field positions");
}

static void check_button_click(void)
{
    KitObject *b = kit_create("Button", note, 0, 3);
    KitValue text = {KIT_VALUE_TEXT, 0, "OK"};
    KitSize want;
    KitCanvas c = canvas();
    kit_set(b, KIT_PROP_TEXT, &text);
    kit_measure(b, &want);
    kit_place(b, (KitRect){10, 10, 60, 24});
    reset_notes();
    bool ok = want.w == 32 && want.h == 24;
    send(b, KIT_EV_BUTTON, 20, 20, true);
    kit_draw(b, &c);
    ok = ok && pixels[10 * CW + 10] == role(KIT_ROLE_DARK);
    send(b, KIT_EV_BUTTON, 20, 20, false);
    ok = ok && clicks == 1 && last_click == 3;
    send(b, KIT_EV_BUTTON, 20, 20, true);
    send(b, KIT_EV_BUTTON, 200, 20, false);
    ok = ok && clicks == 1;
    kit_draw(b, &c);
    ok = ok && pixels[10 * CW + 10] == role(KIT_ROLE_LIGHT);
    KitValue off = {KIT_VALUE_INT, 0, 0};
    kit_set(b, KIT_PROP_ENABLED, &off);
    click_at(b, 20, 20);
    ok = ok && clicks == 1;
    kit_destroy(b);
    report("button_click", ok, "button press, release or disabled state");
}

void check_controls(void)
{
    check_iconbar_click();
    check_iconbar_disabled();
    check_tooltip_delay();
    check_scrollbar_drag();
    check_scrollbar_icons();
    check_status_fields();
    check_button_click();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
