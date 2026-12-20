/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The System Settings corner at the right end of the menu bar (spec/abi/libgui-v1.md, global menu
// bar), in place of the Logo button. A gear on a workstation button, the toolbar atlas's
// KIT_ICON_GEAR or else the theme's settings icon drawn in the bar's ink, opens a drop-down, the
// menu bar's card (menudrop.HC) as pane MENU_SYSTEM: every theme in /SYS/THEMES by name, the shown
// one checked, then DESKTOP's windows by name in slot order, the focused one checked and each
// minimised one marked with a -, then About
// CONS-32. Choosing a theme switches to it, and a window raises and focuses it, showing it again
// when it was hidden, as the taskbar that the V2 display no longer has did; the tree is built as it
// opens, so the corner lists them whichever window's menus the bar shows. About opens a small text
// pane whose task, a function of the GUI's, prints the kernel's version line and then waits.

#define SYS_ICON 16
#define SYS_ICON_BYTES (SYS_ICON * SYS_ICON)
#define SYS_ATLAS "/SYS/ICONS/TOOLBAR.ICN"
#define SYS_ATLAS_GEAR 17 // LIBKIT's KIT_ICON_GEAR
#define SYS_THEMES "/SYS/THEMES"
#define SYS_THEMES_MAX 32
#define SYS_THEME 1 // the commands of a theme item and of About
#define SYS_ABOUT 2
#define SYS_WINDOW 16 // the window in pane slot command - SYS_WINDOW
#define SYS_ABOUT_TITLE "About CONS-32"

static CoreResource gear_pixels;
static CoreView gear_view;
static U8 gear_data[SYS_ICON_BYTES];
static U8 sys_list[SYS_THEMES_MAX * (GUI_NAME_MAX + 2) + 1];

static Bool SysGearHit(I32 x)
{
    return x >= SYS_GEAR_X && x < SYS_GEAR_X + SYS_GEAR_W;
}

// An 8 x 8 gear for a theme with neither the atlas nor a settings icon, such as WORK on a disk
// without the toolbar atlas.
static U8 sys_gear_rows[8] = {0x18, 0x5A, 0x3C, 0xE7, 0xE7, 0x3C, 0x5A, 0x18};

// The gear: icon 17 of the atlas, whose index 0 is transparent, or else the theme's 8 x 8 settings
// icon, or the GUI's own, doubled, in ink.
static U0 SysGearPicture(class GuiState *g, U32 ink)
{
    U32 count = 0;
    I32 icon = IconFind(&g->theme, "settings");
    U8 *rows = icon >= 0 ? g->theme.icons[icon].rows : sys_gear_rows;

    memset(gear_data, 0, sizeof(gear_data));
    if (FileReadAt(SYS_ATLAS, (U8 *)&count, 4, 0) == 4 && count > SYS_ATLAS_GEAR &&
        FileReadAt(SYS_ATLAS, gear_data, SYS_ICON_BYTES, 4 + SYS_ATLAS_GEAR * SYS_ICON_BYTES) == SYS_ICON_BYTES) {
        return;
    }
    memset(gear_data, 0, sizeof(gear_data));
    for (I32 r = 0; r < SYS_ICON; r++) {
        for (I32 c = 0; c < SYS_ICON; c++) {
            if (rows[r / 2] & (128u >> (c / 2))) {
                gear_data[r * SYS_ICON + c] = ink;
            }
        }
    }
}

// Draws the gear's button, pressed while its drop-down is open, and the gear over it. The picture
// is uploaded once, and again only when a loan took its view.
static U0 SysGearDraw(class GuiState *g, Bool open, U32 ink)
{
    CoreSurface info;
    CoreSurface s = {0, SYS_ICON, SYS_ICON, SYS_ICON, 8, CORE_VRAM, 0, 0};
    CoreRect src = {0, 0, SYS_ICON, SYS_ICON};

    ArtButton(SYS_GEAR_X, 0, SYS_GEAR_W, open);
    if (!gear_pixels && !failure) {
        failure = core_alloc(display, CORE_VRAM, SYS_ICON_BYTES, 0, &gear_pixels);
    }
    if (!failure && (!gear_view || core_view_info(display, gear_view, &info))) {
        failure = core_view(display, gear_pixels, &s, &gear_view);
        SysGearPicture(g, ink);
        if (!failure) {
            failure = core_upload(display, gear_pixels, 0, gear_data, SYS_ICON_BYTES, NULL);
        }
    }
    if (!failure && ScreenDraft()) {
        failure = draw_key(&draft, back, SYS_GEAR_X + 4, 0, gear_view, src, 0, 0);
    }
}

static CoreResource plain_pixels;
static CoreView plain_views[2];
static U32 plain_inks[2] = {~0u, ~0u};
static U8 plain_data[SYS_ICON_BYTES];

// The gear in two colours for a look without the menu bar, whose bar keeps to its theme's roles:
// the same picture, every set pixel in ink on paper, uploaded as view k (0 closed, 1 open) when
// its colours change.
static U0 SysGearPlainView(class GuiState *g, I32 k, U32 ink, U32 paper)
{
    U32 inks = (ink & 255) | (paper & 255) << 8;

    CoreSurface info;
    CoreSurface s = {k * SYS_ICON_BYTES, SYS_ICON, SYS_ICON, SYS_ICON, 8, CORE_VRAM, 0, 0};

    if (!plain_pixels && !failure) {
        failure = core_alloc(display, CORE_VRAM, 2 * SYS_ICON_BYTES, 0, &plain_pixels);
    }
    if (!failure && (!plain_views[k] || core_view_info(display, plain_views[k], &info))) {
        failure = core_view(display, plain_pixels, &s, &plain_views[k]);
        plain_inks[k] = ~0u;
    }
    if (!failure && plain_inks[k] != inks) {
        SysGearPicture(g, ink | 1); // any nonzero ink marks the pixels the loop below colours
        for (I32 i = 0; i < SYS_ICON_BYTES; i++) {
            plain_data[i] = gear_data[i] ? ink : paper;
        }
        failure = core_upload(display, plain_pixels, k * SYS_ICON_BYTES, plain_data, SYS_ICON_BYTES, NULL);
        plain_inks[k] = inks;
    }
}

// The gear at the right end of DESKTOP's bar in a look without the menu bar (chrome.HC), in the
// bar's text colour on the bar's, inverted while its card is open.
static U0 SysCornerDraw(class GuiState *g)
{
    I32 k = drop.open && drop.pane == MENU_SYSTEM;
    U32 paper = k ? g->theme.bar_text : g->theme.bar;
    U32 ink = k ? g->theme.bar : g->theme.bar_text;
    CoreRect src = {0, 0, SYS_ICON, SYS_ICON};

    ScreenFill(SYS_GEAR_X, 0, SYS_GEAR_W, GUI_CELL_H, paper);
    SysGearPlainView(g, k, ink, paper);
    if (!failure && ScreenDraft()) {
        failure = draw_copy(&draft, back, SYS_GEAR_X + 4, 0, plain_views[k], src, 0);
    }
}

// Adds a theme item for name, which ends in .THM, keeping the items in name order.
static U0 SysTheme(class GuiState *g, class MenuTree *t, U8 *name)
{
    I32 n = strlen(name) - 4;
    I32 at = 1;

    if (n <= 0 || n >= GUI_MENU_LABEL || !CompleteSame(name + n, ".THM", 4)) {
        return;
    }
    name[n] = 0;
    while (at < t->count && strcmp(t->items[at].label, name) < 0) {
        at++;
    }
    memmove(&t->items[at + 1], &t->items[at], (t->count - at) * sizeof(GuiMenuItem));
    t->count++;
    memset(&t->items[at], 0, sizeof(GuiMenuItem));
    t->items[at].depth = 1;
    t->items[at].command = SYS_THEME;
    strcpy(t->items[at].label, name);
    if (strlen(name) == strlen(g->theme.name) && CompleteSame(name, g->theme.name, n)) {
        t->items[at].flags = GUI_MENU_CHECKED;
    }
}

// A separator, then an item for each of DESKTOP's windows, named as its title strip names it.
static U0 SysWindows(class GuiState *g, class MenuTree *t)
{
    I32 first = t->count;

    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (!p->used || !g->frames[p->frame].desktop) {
            continue;
        }
        if (t->count == first) {
            MenuRecord(t, 1, "", 0);
            t->items[t->count - 1].flags = GUI_MENU_SEPARATOR;
        }
        MenuRecord(t, 1, "", SYS_WINDOW + i);
        strncpy(t->items[t->count - 1].label, DeskName(p), GUI_MENU_LABEL - 1);
        t->items[t->count - 1].flags = i == g->focus ? GUI_MENU_CHECKED : (p->hidden ? MENU_HIDDEN : 0);
    }
}

// The corner's tree as things are now: a title, the themes, the windows, a separator and About.
static class MenuTree *SysTree(class GuiState *g)
{
    class MenuTree *t = &menu_system;
    I32 count = DirList(SYS_THEMES, sys_list, sizeof(sys_list) - 1);
    U8 *s = sys_list;

    t->count = 0;
    MenuRecord(t, 0, "System", 0);
    for (I32 i = 0; i < count && t->count <= SYS_THEMES_MAX; i++) {
        U8 *end = strchr(s, '\n');
        if (end == NULL) {
            break;
        }
        *end = 0;
        SysTheme(g, t, s);
        s = end + 1;
    }
    SysWindows(g, t);
    MenuRecord(t, 1, "", 0);
    t->items[t->count - 1].flags = GUI_MENU_SEPARATOR;
    MenuRecord(t, 1, SYS_ABOUT_TITLE, SYS_ABOUT);
    t->gen = ++menu_serial;
    return t;
}

static U0 SysOpen(class GuiState *g)
{
    MenuDropFrom(g, SysTree(g), MENU_SYSTEM, -1, 0, GUI_COLUMNS);
}

// The About pane's task: the version line the boot log prints, then it sleeps until the pane's
// close ends it, so that the title never shows done.
static U0 SysAboutText()
{
    "CONS-32 kernel %s\n", KernelRelease();
    while (true) {
        TaskSleep(1000);
    }
}

static U0 SysAbout(class GuiState *g)
{
    class Pane *focused = g->focus >= 0 ? &g->panes[g->focus] : NULL;
    I32 pane;

    g->opening.spawn = &SysAboutText;
    pane = PaneSplit(g, focused, SYS_ABOUT_TITLE, NULL);
    g->opening.spawn = NULL;
    if (pane < 0) {
        CmdlineMessage(g, "no room for a pane: ", SYS_ABOUT_TITLE);
        return;
    }
    FocusSet(g, pane);
}

// A window item: focuses the window in pane slot slot, which raises it and shows it when hidden.
static U0 SysWindowShow(class GuiState *g, I32 slot)
{
    class Pane *p = &g->panes[slot];

    if (p->used && p->frame == g->frame && ON_DESK(g)) {
        FocusSet(g, slot);
    }
}

// The chosen item of the corner's drop-down, which has closed.
static U0 SysChoose(class GuiState *g, GuiMenuItem *item)
{
    if (item->command == SYS_ABOUT) {
        SysAbout(g);
    } else if (item->command == SYS_THEME && ThemeSwitch(g, item->label) != 0) {
        CmdlineMessage(g, "cannot load theme: ", item->label);
    } else if (item->command >= SYS_WINDOW && item->command - SYS_WINDOW < GUI_PANES_MAX) {
        SysWindowShow(g, item->command - SYS_WINDOW);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
