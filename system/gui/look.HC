/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../include/software_font.h"

// The look of the screen (GUI plan G2 Task 6): the raster work that draws pane borders and icons,
// Friendly's large font and the display Copper band that shows it, and switching themes live.
//
// The large font (ruling R4). font=large in the theme makes, once, a 16 x 16 glyph set from the
// 8 x 16 font in Font RAM by doubling each glyph's columns, puts it in glyph RAM from byte 8,192,
// and commits a display Copper list whose GLYPH_CONTROL and GLYPH_FONT moves give rows 0 to 15,
// the frame bar's band, 16 x 16 cells from that set and every later row the 8 x 16 font again.
// The frame bar then lays out 64 cells of 16 pixels with an icon on each button (chrome.HC).

#define LOOK_FONT_GLYPHS 256
#define LOOK_FONT_ROWS 16

static U8 look_font[LOOK_FONT_GLYPHS * LOOK_FONT_ROWS * 2];
static Bool look_font_made;
static Bool look_logged; // a failure has been logged since the screen opened

static class Theme theme_next; // a theme being loaded by theme NAME

// Logs the first failure since the screen opened, GUI look error WHAT STATUS.
static U0 LookError(U8 *what, I32 status)
{
    if (!look_logged) {
        "GUI look error %s %d\n", what, status;
    }
    look_logged = true;
}

// Loads the 16 x 16 set into glyph RAM, making it the first time. The plane is in 8 x 16 cells
// (ScreenOpen), so ScreenFont counts glyphs of 16 bytes: byte 8,192 is glyph 512.
static I32 LookFontLoad()
{
    U32 wide;
    I32 i;

    if (!look_font_made) {
        const volatile U8 *rows = software_font();
        for (i = 0; i < LOOK_FONT_GLYPHS * LOOK_FONT_ROWS; i++) {
            wide = IconWide(rows[i]);
            look_font[2 * i] = wide >> 8;
            look_font[2 * i + 1] = wide & 0xFF;
        }
        look_font_made = true;
    }
    return ScreenFont(LOOK_LARGE_FONT * 2, look_font, sizeof(look_font));
}

// After the screen opens (fresh: a new session) or the theme changes: the theme's icons into
// scratch, and the large font and its band, or no band. A failure is logged and leaves the frame
// bar in the normal font, or the icons after it undrawn.
static U0 LookScreen(class GuiState *g, Bool fresh)
{
    I32 status;

    if (fresh) {
        look_logged = false;
    }
#ifdef GUI_V2
    if (CompactDisplay()) {
        g->theme.large = false;
        ArtOpen(&g->theme);
    }
#endif
    status = IconsUpload(&g->theme);
    if (status != 0) {
        LookError("icons", status);
    }
    g->large = false;
    status = g->theme.large ? LookFontLoad() : CONS32_DEVICE_OK;
    if (status != CONS32_DEVICE_OK) {
        LookError("font", status);
    } else if (g->theme.large) {
        status = LookBand();
        g->large = status == CONS32_DEVICE_OK;
    }
    if (!g->large) {
        status = ScreenDisable();
    }
    if (status != CONS32_DEVICE_OK) {
        LookError("band", status);
    }
}

// The frame bar's icons, where ChromeBar leaves their cells transparent.
static U0 LookBar(class GuiState *g)
{
    I32 unit = BarUnit(g);
    I32 left = 1;
    U32 fg;
    U32 bg;
    I32 i;

    for (i = 0; i < g->frame_count && left * unit < GUI_WIDTH; i++) {
        BarColours(g, i, &fg, &bg);
        IconQueue(BarIcon(g, i), left * unit, 0, fg, bg);
        left += BarWidth(g, i) + 1;
    }
    left = LogoColumn(g);
    if (left >= 0) {
        IconQueue(LogoIcon(g), left * unit, 0, g->theme.icon, g->theme.icon_back);
    }
}

// Queues what the raster lacks in this draw and starts it: in a raster draw, the frame bar's icons
// and each shown text pane's border, and each shown pane's title icon in a raster draw or while
// it has pages to draw (icons says some pane has), which PaneTitle gives it when the focus it is
// drawn for changes, as its colours invert with the title's. A layout change or a new theme is a
// raster draw. Returns whether a queue started, so the draw presents.
static Bool LookDraw(class GuiState *g, Bool icons)
{
    Bool raster = g->raster_pages > 0;
    class Pane *p;
    I32 i;

    if (!raster && !icons) {
        return false;
    }
    if (raster) {
        LookBar(g);
    }
    for (i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (!p->used || p->frame != g->frame) {
            continue;
        }
        if (raster) {
            BorderQueue(p, &g->theme);
        }
        if (raster || p->icon_pages > 0) {
            IconTitle(p, &g->theme);
        }
        if (p->icon_pages > 0) {
            p->icon_pages--;
        }
    }
    return LookSubmit();
}

// theme NAME: loads /SYS/THEMES/NAME.THM and, when it loads, makes it the theme: palette entries
// 0 to 15, the text inks, the icons, the font and everything redrawn, logging GUI theme NAME, and
// tells every pixel window (ThemeBroadcast). Otherwise ThemeLoad has logged the problem and the
// current theme stays. The scene pane is placed again, as its key is the body colour. Returns 0
// or -1.
static I32 ThemeSwitch(class GuiState *g, U8 *name)
{
    if (ThemeLoad(name, &theme_next) != 0) {
        return -1;
    }
    if (g->scene_pane >= 0 && g->panes[g->scene_pane].used) {
        g->panes[g->scene_pane].place = true;
    }
    memcpy(&g->theme, &theme_next, sizeof(g->theme));
    TextPaneInks(&g->theme);
    "GUI theme %s\n", g->theme.name;
    g->dirty = GUI_DIRTY_ALL;
    g->raster_pages = GUI_RASTER_PAGES;
    if (!g->lent) {
        LookScreen(g, false);
    }
    ThemeBroadcast(g);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
