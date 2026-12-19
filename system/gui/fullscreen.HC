/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Full-screen programs (GUI plan G2 Task 5, ADR 0028 section 3 and Amendment 1 section A1): the GUI
// offers its screen, so a program that opens graphics on a text console, such as a
// LIBGFX DEFAULT or BUFFERED_1024 program run from the command line, borrows it. The kernel tells
// the GUI with event type 9 on console 1: subtype 1 lent, 2 held, 3 returned, the borrower's task
// id in bits 15:8. While lent the GUI makes no graphics call. Outside compact, Ctrl+Alt+F12 holds
// the borrower and gives the screen back (held), and the borrower's end gives it back too
// (returned); either way the GUI reopens its graphics session, retrying each turn while that fails,
// and redraws everything. After a hold
// the command line asks End or Keep: e ends the program, k keeps it held, and held lists the kept
// ones, which resume ID gives the screen again. The Desktop menu's Resume and End items do the same
// (FullChoose). A held program that ends, killed from the rescue
// SHELL say, drops out of held, or out of the question with ended: T. A lost type-9 event is made
// good once a second (FullLost). Log lines: GUI lent T, GUI held T, GUI resume T, GUI returned T
// and GUI lost T.

#define FULL_CHAR 7u
#define FULL_LENT 1u
#define FULL_HELD 2u
#define FULL_RETURNED 3u
#define FULL_UNSAVED 0x10000u // a returned borrower the hold ended, as its save did not fit

#ifdef GUI_V2
static U32 compact_epoch;
#endif

// Graphics in buffered 1024 x 768, lent to full-screen programs, with the glyph plane in 8 x 16.
// At boot (boot set) each failure is logged and a failed lend is not fatal. Returns 0, or the
// first failure status. V2 holds its original CORE context across loans.
static I32 ScreenOpen(Bool boot)
{
    I32 status = DisplayOpen(boot);

    if (status != CONS32_DEVICE_OK) {
        if (boot) {
            "GUI graphics error %d\n", status;
        }
        return status;
    }
#ifdef GUI_V2
    // Compact can relinquish the raster, but has no hold or resume.
    if (CompactDisplay()) {
        compact_epoch = GraphicsEpoch();
        status = ScreenPlane();
        return status ? status : GraphicsYieldOnAcquire(1);
    }
#endif
    status = GraphicsLend(1);
    if (status != 0 && boot) {
        "GUI lend error %d\n", status;
    } else if (status != 0) {
#ifndef GUI_V2
        ScreenClose();
#endif
        return status;
    }
    status = ScreenPlane();
    if (status != CONS32_DEVICE_OK) {
        if (boot) {
            "GUI glyphs error %d\n", status;
        }
#ifndef GUI_V2
        ScreenClose();
#endif
        return status;
    }
    return 0;
}

// Opens graphics again after a full-screen program (ScreenBack). Until it succeeds the GUI stays
// lent, drawing nothing, and the main loop calls this again each turn.
// The first failure is logged, GUI reopen error N, and then the success, GUI reopen done. On
// success everything is redrawn, the palette too, with the icons, font and Copper band set up
// again (look.HC), and lending is armed again. Releases that came while lent were dropped, so a
// divider drag ends and no key stays pressed on the command line.
static U0 ScreenReopen(class GuiState *g)
{
    I32 status = ScreenOpen(false);

    if (status != 0) {
        if (!g->reopen_failed) {
            "GUI reopen error %d\n", status;
        }
        g->reopen_failed = true;
        return;
    }
    if (g->reopen_failed) {
        "GUI reopen done\n";
    }
#ifdef GUI_V2
    DeskCancel();
    // The loan may have overwritten the window textures that draw lists keep.
    DrawLost(g);
#endif
    // A full-screen program such as GRAVITAS can opt the system console out on exit.
    ConPointer(1, 1);
    ResetCapture(g);
    g->reopen = false;
    g->reopen_failed = false;
    g->lent = false;
    g->drag = -1;
    g->drag_at = -1;
    memset(g->cmdline_keys, 0, sizeof(g->cmdline_keys));
    g->dirty = GUI_DIRTY_ALL;
    g->raster_pages = GUI_RASTER_PAGES;
    LookScreen(g, true);
#ifndef GUI_V2
    SceneRenew(g);
#endif
}

// The screen is back: the borrower left the GUI's display registers and nothing else, so the GUI
// restores its CORE epoch on V2 or reopens the session on V1 (ScreenReopen).
static U0 ScreenBack(class GuiState *g)
{
    if (g->reopen) {
        return;
    }
#ifndef GUI_V2
    ScreenClose();
#endif
    g->reopen = true;
    g->reopen_failed = false;
    ScreenReopen(g);
}

// Whether task is held by the hold key.
static Bool FullHeld(I32 task)
{
    KTaskInfo info;

    return TaskInfo(task, &info) == 0 && info.state == TASK_HELD;
}

// Drops the kept programs that are no longer held: ended, or resumed some other way.
static U0 FullPurge(class GuiState *g)
{
    I32 i = 0;

    while (i < g->held_count) {
        if (FullHeld(g->held[i])) {
            i++;
            continue;
        }
        g->held[i] = g->held[--g->held_count];
    }
}

// Keeps held program task for resume, logging GUI held T.
static U0 FullKeep(class GuiState *g, I32 task)
{
    I32 i;

    FullPurge(g);
    for (i = 0; i < g->held_count && g->held[i] != task; i++) {
    }
    if (i == g->held_count && g->held_count < GUI_HELD_MAX) {
        g->held[g->held_count++] = task;
    }
    "GUI held %d\n", task;
}

// Ends held program task, which drops out of held, saying ended T. The program may have ended
// meanwhile and its id been reused, so only a held one is killed.
static U0 FullEnd(class GuiState *g, I32 task)
{
    U8 id[12];

    if (FullHeld(task)) {
        TaskKill(task);
    }
    for (I32 i = 0; i < g->held_count; i++) {
        if (g->held[i] == task) {
            g->held[i] = g->held[--g->held_count];
            break;
        }
    }
    id[0] = 0;
    AppendDecimal(id, task);
    CmdlineMessage(g, "ended ", id);
}

// The held program's End/Keep answer: e or E ends it, k or K keeps it held. Other characters wait.
static U0 FullAnswer(class GuiState *g, U32 c)
{
    U8 id[12];

    id[0] = 0;
    AppendDecimal(id, g->asking);
    if (c == 'k' || c == 'K') {
        FullKeep(g, g->asking);
        CmdlineMessage(g, "kept: resume ", id);
    } else if (c == 'e' || c == 'E') {
        FullEnd(g, g->asking);
    } else {
        return;
    }
    g->asking = 0;
}

// Asks End or Keep for held program task. A program still waiting for its answer is kept first,
// so the kernel's hold of it stays visible to held and resume.
static U0 FullAsk(class GuiState *g, I32 task)
{
    U8 text[GUI_CMDLINE_MAX + 1];

    if (g->asking > 0 && g->asking != task) {
        FullKeep(g, g->asking);
    }
    g->asking = task;
    strcpy(text, "held ");
    AppendDecimal(text, task);
    strcat(text, ": e ends it, k keeps it");
    CmdlineMessage(g, text, "");
}

// An event of console 1 for full-screen programs: a type-9 event, or a character while the
// End/Keep question waits for its answer (route.HC).
static U0 FullscreenEvent(class GuiState *g, U32 event)
{
    U32 subtype = event & 0xFFu;
    I32 task = (event >> 8) & 0xFFu;

    if (event >> 24 == FULL_CHAR) {
        FullAnswer(g, event & 0x1FFFFFu);
    } else if (subtype == FULL_LENT) {
        g->lent = true;
        g->lent_task = task;
        "GUI lent %d\n", task;
    } else if (subtype == FULL_HELD && g->lent) {
        ScreenBack(g);
        FullAsk(g, task);
    } else if (subtype == FULL_RETURNED && g->lent) {
        ScreenBack(g);
        "GUI returned %d\n", task;
        if (event & FULL_UNSAVED) {
            CmdlineMessage(g, "ended: no room to hold it", "");
        }
    }
}

// Once a second while lent, recover a lost type-9 event. The borrower may still
// be running after GraphicsReturn, or already held while HOLD is still saving.
// Ownership changes only once the screen is back.
static U0 FullLost(class GuiState *g)
{
    I32 task = g->lent_task;

    if (!GraphicsOwned()) {
        return;
    }
    "GUI lost %d\n", task;
    ScreenBack(g);
    if (FullHeld(task)) {
        FullAsk(g, task);
    } else {
        "GUI returned %d\n", task;
    }
}

// Once a second: kept programs that ended drop out of held, a program that ended while its End/Keep
// question waited drops out of it, saying ended: T, and a lost type-9 event is made good.
static U0 FullscreenCheck(class GuiState *g)
{
    U8 id[12];

#ifdef GUI_V2
    // A full input ring can lose even the first type-9 event.
    if (CompactDisplay() && !g->lent && GraphicsEpoch() != compact_epoch) {
        g->lent = true;
        g->lent_task = 0;
    }
#endif
    if (!g->held_count && !g->asking && !g->lent) {
        return;
    }
    FullPurge(g);
    if (g->asking > 0 && !FullHeld(g->asking)) {
        id[0] = 0;
        AppendDecimal(id, g->asking);
        CmdlineMessage(g, "ended: ", id);
        g->asking = 0;
    }
    if (g->lent && !g->reopen) {
        FullLost(g);
    }
}

// held: lists the kept programs, held: T NAME, ..., or held: none.
static I32 CommandHeld(class GuiState *g, U8 *args)
{
    U8 text[GUI_CMDLINE_MAX + 1];
    U8 name[TASK_NAME_SIZE + 1];
    KTaskInfo info;
    I32 i;

    FullPurge(g);
    strcpy(text, g->held_count == 0 ? "held: none" : "held:");
    for (i = 0; i < g->held_count && TaskInfo(g->held[i], &info) == 0; i++) {
        strcat(text, i == 0 ? " " : ", ");
        AppendDecimal(text, g->held[i]);
        strcat(text, " ");
        memcpy(name, info.name, TASK_NAME_SIZE);
        name[TASK_NAME_SIZE] = 0;
        strcat(text, name);
    }
    CmdlineMessage(g, text, "");
    return COMMAND_NO_PANE;
}

// Gives kept program task the screen again (GraphicsResume), logging GUI resume T. what names the
// program in a refusal. Returns COMMAND_NO_PANE, or COMMAND_FAILED with a message.
static I32 FullResume(class GuiState *g, I32 task, U8 *what)
{
    I32 i;
    I32 result;

    FullPurge(g);
    for (i = 0; i < g->held_count && g->held[i] != task; i++) {
    }
    if (i == g->held_count || task <= 0) {
        CmdlineMessage(g, "not held: ", what);
        return COMMAND_FAILED;
    }
    result = GraphicsResume(task);
    if (result != 0) {
        CmdlineMessage(g, result == -6 ? "busy, try again: resume " : "cannot resume ", what);
        return COMMAND_FAILED;
    }
    g->held[i] = g->held[--g->held_count];
    g->lent = true;
    g->lent_task = task;
    "GUI resume %d\n", task;
    return COMMAND_NO_PANE;
}

// resume ID: gives the kept program ID the screen again (FullResume).
static I32 CommandResume(class GuiState *g, U8 *args)
{
    U8 *at = args;
    I32 task = PixelsNumber(&at);

    if (*at) {
        CmdlineMessage(g, "not held: ", args);
        return COMMAND_FAILED;
    }
    return FullResume(g, task, args);
}

// The Desktop menu's Resume and End items for held program task (menu_tree.HC), as resume ID and
// the End/Keep question's e do. A program whose question still waits is kept first to resume it,
// which answers the question either way.
static U0 FullChoose(class GuiState *g, I32 task, Bool end)
{
    U8 id[12];

    if (task == g->asking) {
        g->asking = 0;
        if (!end) {
            FullKeep(g, task);
        }
    }
    if (end) {
        FullEnd(g, task);
        return;
    }
    id[0] = 0;
    AppendDecimal(id, task);
    FullResume(g, task, id);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
