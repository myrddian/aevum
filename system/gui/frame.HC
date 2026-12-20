/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Frames (GUI plan G2 Task 3): named layouts of panes, one shown at a time, with the shown one
// highlighted in the frame bar. Each keeps its own pane tree (layout.HC) and focused pane, and the
// programs in hidden frames keep running. The first, MAIN, is made at start.

// The frame called name, or frame_count when there is none.
static I32 FrameFind(class GuiState *g, U8 *name)
{
    I32 i;

    for (i = 0; i < g->frame_count; i++) {
        if (strcmp(g->frames[i].name, name) == 0) {
            return i;
        }
    }
    return g->frame_count;
}

#ifdef GUI_V2
static U0 DrawShown(class GuiState *g); // draw_service.HC
#endif

// Shows the frame called name, making it, with one SHELL pane or TERM window (TermShell), when
// there is none, and gives the typing to its focused pane rather than the command line. Logs GUI
// frame NAME, and refuses a seventeenth frame or a name over 40 characters with GUI frame refused.
static U0 FrameSwitch(class GuiState *g, U8 *name)
{
    I32 i = FrameFind(g, name);

    g->cmdline_focus = false;
    g->dirty |= GUI_DIRTY_CMDLINE;
    if (i == g->frame_count && (i == GUI_FRAMES_MAX || strlen(name) > GUI_NAME_MAX || !*name)) {
        "GUI frame refused\n";
        return;
    }
#ifdef GUI_V2
    if (!strcmp(name, DESK_NAME)) {
        ObjectRefresh(g);
    }
#endif
    if (i == g->frame && i < g->frame_count) {
        return;
    }
#ifdef GUI_V2
    DeskCancel();
    g->dirty |= GUI_DIRTY_DOC;
#endif
    scroll_drag = NULL;
    g->frame = i;
    g->drag = -1;
    g->dirty |= GUI_DIRTY_BAR | GUI_DIRTY_DESKTOP;
    "GUI frame %s\n", name;
    if (i == g->frame_count) {
        strcpy(g->frames[i].name, name);
        g->frames[i].root = -1;
        g->frames[i].focus = -1;
        g->frame_count++;
#ifdef GUI_V2
        g->frames[i].desktop = strcmp(name, DESK_NAME) == 0;
#endif
        I32 shell = TermShell(g, NULL, true);
        g->frames[i].focus = shell >= 0 ? shell : -1;
    }
    FocusSet(g, g->frames[i].focus);
#ifdef GUI_V2
    DrawShown(g);
#endif
}

// The Desktop menu's New Frame: makes and shows the first of FRAME2, FRAME3, ... that no frame is
// called, as frame NAME does. With every frame in use it does nothing but log GUI frame refused.
static U0 FrameNew(class GuiState *g)
{
    U8 name[GUI_NAME_MAX + 1];

    if (g->frame_count >= GUI_FRAMES_MAX) {
        "GUI frame refused\n";
        return;
    }
    for (I32 n = 2; n <= GUI_FRAMES_MAX + 1; n++) {
        strcpy(name, "FRAME");
        AppendDecimal(name, n);
        if (FrameFind(g, name) == g->frame_count) {
            break;
        }
    }
    FrameSwitch(g, name);
}

// F12: the frame after the shown one, round to the first.
static U0 FrameNext(class GuiState *g)
{
    if (g->frame_count > 1) {
        FrameSwitch(g, g->frames[(g->frame + 1) % g->frame_count].name);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
