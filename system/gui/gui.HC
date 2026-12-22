/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// /BIN/GUI, the GUI session program (GUI plan G2, the GUI shell design section 2). /SYS/BOOT.CFG
// names it with SESSION=/BIN/GUI, USER= and THEME=. It makes the user's home directory, starts a
// rescue SHELL on console 2 (Ctrl+Alt+F2 shows it), takes the screen in buffered 1024 x 768,
// lends it to full-screen programs (fullscreen.HC), loads the theme and draws the chrome and the
// frames of panes, starting with MAIN's one pane, which runs /BIN/SHELL. Its own console, 1, holds
// one log line per event, which MCP console_cells 1 reads, and takes the keyboard and the pointer.
// The main loop waits for a frame, routes console 1's events, draws what changed and presents.
#include "gui.h"
#include "../include/aevum_block.h"
static Bool glyph_activity;
#ifdef GUI_V2
#include "display_v2.HC"
#else
#include "display_v1.HC"
#endif

// The compact rasterizer and both glyph-plane backends share this cell format.
static U32 ScreenCell(U32 glyph, U32 fg, U32 bg, U32 transparent)
{
    return (glyph & 4095) | (fg & 255) << 12 | (bg & 255) << 20 | (transparent != 0) << 28;
}

static class GuiState gui;

#include "config.HC"
#include "theme.HC"
#include "theme_service.HC"
#include "pane_ink.HC"
#ifdef GUI_V2
#include "workstation.HC"
#endif
#include "chrome.HC"
#include "task_tree.HC"
#include "pane.HC"
#include "text_pane.HC"
#include "bench.HC"
#include "pixel_pane.HC"
#include "scene_pane.HC"
#include "icons.HC"
#include "border.HC"
#include "look.HC"
static U0 ResetCapture(class GuiState *g);
#include "fullscreen.HC"
#include "layout.HC"
#include "term_wait.HC"
#include "term_open.HC"
#include "frame.HC"
#include "route.HC"
#include "doc.HC"
#include "cmdline.HC"
#include "complete.HC"
#include "history.HC"
#include "saved.HC"
#include "commands.HC"
#include "clipboard.HC"
#include "console_service.HC"
#include "service.HC"
#include "menu_tree.HC"
#ifdef GUI_V2
#include "damage.HC"
#include "windows.HC"
#include "drag.HC"
#include "objects.HC"
#include "folders.HC"
#include "object_actions.HC"
#include "inspector.HC"
#include "desktop_ipc.HC"
#include "desktop.HC"
#include "menudrop.HC"
#include "runbox.HC"
#include "syscorner.HC"
#include "menubar.HC"
#include "menu_input.HC"
#include "wallpaper.HC"
#include "shadows.HC"
#include "repair.HC"
#include "compose.HC"
#include "tile_gpu.HC"
#endif
#include "surface.HC"
#include "menu_service.HC"
#include "class_file.HC"
#include "class_scan.HC"
#include "registry.HC"
#include "draw_service.HC"
#include "launcher.HC"
#include "session.HC"

#define GUI_SECOND_MS 1000

// Console 1's events, routed as they come (route.HC), so a key reaches the focused pane's console
// in the frame the GUI takes it; then a dragged divider moves.
static U0 EventsDrain(class GuiState *g)
{
    // Preserve button/key boundaries and every application stroke.
    U32 last = 0;
    while (EventAvail()) {
        U32 event = GetEvent();
#ifdef GUI_V2
        if (CompactDisplay() && event >> 24 == ROUTE_MOTION) {
            pointer_seen = true;
            compact_present = true;
        }
        if ((swallow || scroll_drag) && event >> 24 == ROUTE_MOTION) {
            last = event;
            continue;
        }
#endif
        if (last) {
            RouteEvent(g, last);
            last = 0;
        }
        RouteEvent(g, event);
    }
    if (last) {
        RouteEvent(g, last);
    }
    RouteFrame(g);
}

// Once a second: the frame rate over that second and the free disk, redrawn when they change.
// Only the who line shows them, so without it they are not measured. Returns whether the second
// ended.
static Bool StatusTick(class GuiState *g, U32 *since, U32 *frames)
{
    U32 now = TimeMs();
    U32 free_kib;

    if (now - *since < GUI_SECOND_MS) {
        return false;
    }
    if (rows_gone) {
        *since = now;
        *frames = 0;
        return true;
    }
    free_kib = DiskFree() * 512 / 1024;
    U32 elapsed = now - *since;
    U32 rate = (*frames * GUI_SECOND_MS + elapsed / 2) / elapsed;
    if (rate != g->fps || free_kib != g->free_kib) {
        g->fps = rate;
        g->free_kib = free_kib;
        g->dirty |= GUI_DIRTY_WHO;
    }
    *since = now;
    *frames = 0;
    return true;
}

static U0 GuiStart(class GuiState *g)
{
    U8 theme[GUI_NAME_MAX + 1];
    U8 bench[GUI_BENCH_MAX + 1];

    memset(g, 0, sizeof(*g));
#ifdef GUI_V2
    rows_gone = CompactDisplay();
#endif
    ConfigRead(g->user, theme, bench);
    BenchConfig(g, bench);
    HomeMake(g);
    HistoryLoad(g);
    SavedLoad(g);
    RescueStart(g);
    ThemeLoad(theme, &g->theme);
    TextPaneInks(&g->theme);
    "GUI theme %s\n", g->theme.name;
    g->focus = -1;
    g->drag = -1;
    g->scene_pane = -1;
    g->area_columns = GUI_COLUMNS;
    g->area_rows = AreaRows();
    BenchArea(g);
    g->free_kib = DiskFree() * 512 / 1024;
    g->dirty = GUI_DIRTY_ALL;
    g->raster_pages = GUI_RASTER_PAGES;
    ConPointer(1, 1);
    FrameSwitch(g, "MAIN");
#ifdef GUI_V2
    U8 mode[5];
    if (rows_gone) {
        desk_bottom = TaskRow() * GUI_CELL_H; // above the taskbar on the screen's last row
    }
    shadows = CompactDisplay() && !(ConfigValue(gui_config, "SHADOWS=", mode, 4) && !strcmp(mode, "OFF"));
    live_move = ConfigValue(gui_config, "DRAG=", mode, 4) && !strcmp(mode, "LIVE");
    live_size = ConfigValue(gui_config, "RESIZE=", mode, 4) && !strcmp(mode, "LIVE");
    if (!g->bench && ConfigValue(gui_config, "DESKTOP=", mode, 3) && !strcmp(mode, "ON")) {
        FrameSwitch(g, DESK_NAME);
    }
#endif
    ClassesLoad(g); // last, so that its bar message is the one left
}

// Draws pane p of the shown frame, all of it for force. Returns whether anything was drawn.
static Bool PaneDraw(class Pane *p, class Theme *t, I32 force)
{
    U32 changed = p->changed;

    if (p->kind == PANE_TEXT) {
        TextPaneDraw(p, t, force);
        return force || p->changed != changed;
    }
    if (force) {
        p->pages = GUI_RASTER_PAGES;
        p->title_dirty = true;
    }
    if (p->kind == PANE_PIXELS || p->kind == PANE_SHARED) {
        PixelPaneDraw(p, t);
#ifndef GUI_V2
    } else {
        ScenePaneDraw(p, t);
#endif
    }
    return force || p->presented;
}

// Draws what changed: the chrome, then the shown frame's panes over the desktop, all of them when
// the desktop was redrawn, which then redraws the desktop's raster too, with the borders and icons
// look.HC queues. Presents after a raster draw: glyph cells and palette entries show as written.
// Returns whether anything was drawn; g->presented says whether it presented.
static Bool Draw(class GuiState *g)
{
    I32 force = (g->dirty & GUI_DIRTY_DESKTOP) != 0;
    Bool drew;
#ifdef GUI_V2
    if (DrawDesk(g)) {
        return DeskDraw(g);
    }
    if (!TileBegin(g)) {
        return false;
    }
#endif
    Bool icons = false;
    I32 i;

    if (force) {
        g->raster_pages = GUI_RASTER_PAGES;
#ifdef GUI_V2
        ScreenLayout();
#endif
    }
    drew = g->dirty != 0 || g->raster_pages > 0;
    g->presented = g->raster_pages > 0;
    if (drew) {
        ChromeDraw(&g->theme, g);
    }
    for (i = 0; i < GUI_PANES_MAX; i++) {
        if (g->panes[i].used && g->panes[i].frame == g->frame) {
            drew = PaneDraw(&g->panes[i], &g->theme, force) || drew;
            g->presented = g->presented || g->panes[i].presented;
            icons = icons || g->panes[i].icon_pages > 0;
        }
    }
#ifdef GUI_V2
    if (run_shown) {
        RunCells(g);
    }
    ScreenCopies();
#else
    SceneFrame(g);
#endif
    if (LookDraw(g, icons)) {
        g->presented = true;
        drew = true;
    }
    ScreenFinish(g);
    if (g->raster_pages > 0) {
        g->raster_pages--;
    }
    return drew;
}

// Once a second: notes ended pane programs, which the who line follows, and drops ended held
// programs.
static U0 SecondChecks(class GuiState *g)
{
    I32 i;

    for (i = 0; i < GUI_PANES_MAX; i++) {
        if (g->panes[i].used) {
            if (g->panes[i].kind == PANE_SHARED) {
                ClientCheck(g, i);
            } else {
                PaneCheck(&g->panes[i], i);
            }
        }
    }
    if (pane_ended) {
        pane_ended = false;
        WhoCheck(g);
    }
    FullscreenCheck(g);
#ifdef GUI_V2
    TermWaitCheck(g);
    RunLapse(g);
    CompactCatchUp();
#endif
}

// A compact frame counts only after its fence publishes. On glyph
// hardware a map write is visible without a raster flip.
static Bool DrawActive(class GuiState *g)
{
    glyph_activity = false;
#ifdef GUI_V2
    if (run_shown != g->cmdline_focus) {
        RunCheck(g);
    }
#endif
    Bool drew = Draw(g);
    if (g->bench) {
        BenchEnd(drew);
    }
#ifdef GUI_V2
    if (CompactDisplay()) {
        return g->presented && compact_activity;
    }
#endif
    return g->presented || glyph_activity;
}

// The main loop. Each turn waits for a frame, unless the last draw presented, which waited for
// one. While a full-screen program has the screen the GUI makes no graphics call: it waits with
// a short service timer. The borrower owns vertical blanks. Keep servicing IPC and the
// return event without competing for each of the borrower's frames (fullscreen.HC).
I32 main()
{
    U32 since;
    U32 frames = 0;
    Bool second;

#ifdef GUI_V2
    // The desktop sizes its initial console before opening the display.
    compact_display = (*AEVUM_IRQ_ENABLE & (1u << 8)) && AEVUM_COMPACT_PROFILE(*AEVUM_SYSTEM_FEATURES);
#endif
    // The service port comes first: the boot shell's TERM opens its window through it.
    ServiceStart();
    GuiStart(&gui);
    if (ScreenOpen(true) != 0) {
        return 1;
    }
    LookScreen(&gui, true);
#ifdef GUI_V2
    DesktopStart();
#endif
    since = TimeMs();
    while (true) {
        if (gui.lent) {
            TaskSleep(125);
#ifdef GUI_V2
        } else if (!gui.presented && held_window >= 0 && !CompactDisplay() &&
                   !(sizing ? live_size : live_move)) {
            // The outline lives on the independent glyph plane. Waiting
            // a whole blank after a motion can leave no time to restore
            // the previous outline and capture the next one.
            TaskSleep(10);
#endif
        } else if (!gui.presented) {
            ScreenWait();
        }
        if (gui.bench) {
            BenchStart();
        }
        EventsDrain(&gui);
        ServiceDrain(&gui);
#ifdef GUI_V2
        DesktopDrain(&gui);
#endif
        LogoCheck(&gui);
        second = StatusTick(&gui, &since, &frames);
        if (second) {
            SecondChecks(&gui);
        }
        if (gui.reopen) {
            ScreenReopen(&gui);
        }
        if (gui.lent) {
#ifdef GUI_V2
            MenuCheck(&gui);
#endif
            gui.presented = false;
            continue;
        }
        if (DrawActive(&gui)) {
            frames++;
        }
        if (second && gui.bench) {
            BenchSecond(&gui);
        }
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
