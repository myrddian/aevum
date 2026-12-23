/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Console windows as TERM (the TERM design, "How the desktop opens console windows"). With TERM=ON
// in /SYS/BOOT.CFG and no BENCH=, a program that would get a text pane runs inside /BIN/TERM
// instead: the boot shell of each new frame, split's SHELL and a program from the command line or
// a desktop object. In a tiled frame TERM's window fills the tile a split makes (PaneReserve); on
// DESKTOP it opens as a floating window. When /BIN/TERM cannot start, the text pane opens as
// before (the design's Anti-goals). Logo, the programs /SYS/PIXELS.TXT lists, gui_console_open and
// the rescue console keep their own panes.
//
// TERM gets its program and arguments packed (TaskRunArgs), so a name with spaces in it stays one
// argument, after --type TEXT when term_type is set: TERM then types TEXT to its program once it
// runs, as the Listener's form (object_actions.HC ObjectListen). On DESKTOP it also gets --size, the
// body of the text pane it replaces (ruling R15). term_wait.HC decides what its window does when
// it comes, and what replaces a frame's shell TERM that never opens one.

#define TERM_ARGV_MAX 1024 // TERM's packed arguments: --type and its text, the program and its own
#define TERM_NOT_STARTED -4 // TermStart's result when /BIN/TERM did not start: open a text pane

#define DESK_TEXT_W (CompactDisplay() ? 560 : 544) // a DESKTOP text pane window, title included
#define DESK_TEXT_H (CompactDisplay() ? 352 : 336)

static U8 *term_type; // the text TERM is to type to its program, or NULL
static U8 term_argv[TERM_ARGV_MAX];

// Whether console windows open as TERM.
static Bool TermOn(class GuiState *g)
{
    return term_on && !g->bench;
}

// Appends the bytes text..text + bytes to term_argv at *used. Returns whether they fit.
static Bool TermArg(I32 *used, U8 *text, I32 bytes)
{
    if (*used + bytes > TERM_ARGV_MAX) {
        return false;
    }
    memcpy(term_argv + *used, text, bytes);
    *used += bytes;
    return true;
}

// Appends args to term_argv at *used as packed arguments: arg_bytes of them already packed, or
// else the words of a string split at runs of spaces, as TaskRunWith splits it. Returns whether
// they fit.
static Bool TermWords(I32 *used, U8 *args, U32 arg_bytes)
{
    I32 length;

    if (arg_bytes) {
        return TermArg(used, args, arg_bytes);
    }
    while (args && *args) {
        while (*args == ' ') {
            args++;
        }
        for (length = 0; args[length] && args[length] != ' '; length++) {
        }
        if (length && (!TermArg(used, args, length) || !TermArg(used, "", 1))) {
            return false;
        }
        args += length;
    }
    return true;
}

// Appends --size and the body of a DESKTOP text pane window, as WxH, to term_argv at *used when
// DESKTOP shows. Returns whether it fit.
static Bool TermSize(class GuiState *g, I32 *used)
{
#ifdef GUI_V2
    U8 size[16];

    if (ON_DESK(g)) {
        size[0] = 0;
        AppendDecimal(size, DESK_TEXT_W);
        strcat(size, "x");
        AppendDecimal(size, DESK_TEXT_H - GUI_CELL_H);
        return TermArg(used, "--size", 7) && TermArg(used, size, strlen(size) + 1);
    }
#endif
    return true;
}

// Packs TERM's arguments into term_argv: --size on DESKTOP, --type and term_type when it is set,
// path, then args. Returns their length, or -1 when they do not fit.
static I32 TermPack(class GuiState *g, U8 *path, U8 *args, U32 arg_bytes)
{
    I32 used = 0;

    if (!TermSize(g, &used)) {
        return -1;
    }
    if (term_type && (!TermArg(&used, "--type", 7) || !TermArg(&used, term_type, strlen(term_type) + 1))) {
        return -1;
    }
    if (path && !TermArg(&used, path, strlen(path) + 1)) {
        return -1;
    }
    return TermWords(&used, args, arg_bytes) ? used : -1;
}

// Starts /BIN/TERM with the bytes packed arguments in term_argv and keeps it the tile a split of p
// makes (a new frame's whole area when p is NULL), focused, for its window. On DESKTOP its window
// opens floating when it comes. shell marks a frame's shell (term_wait.HC). Returns the tile's
// pane, COMMAND_NO_PANE when no tile is kept for it (DESKTOP, or TERM ended first), COMMAND_FAILED
// when no tile is free (TERM is then ended with any program it has started), or TERM_NOT_STARTED.
static I32 TermStart(class GuiState *g, class Pane *p, I32 bytes, Bool shell)
{
    KTaskInfo info;
    I32 task = TaskRunArgs(GUI_TERM, term_argv, bytes, TASK_INTERACTIVE, 0, 0);
    I32 pane;

    if (task < 0) {
        "GUI term error %d\n", task;
        return TERM_NOT_STARTED;
    }
    if (!shell) {
        StartAdd(task, GUI_TERM, false); // a frame's shell gets a text pane instead (term_wait.HC)
    }
#ifdef GUI_V2
    if (ON_DESK(g)) {
        TermWaitAdd(task, shell);
        return COMMAND_NO_PANE;
    }
#endif
    pane = PaneReserve(g, p, task);
    if (pane < 0 && TaskInfo(task, &info) == 0 && info.state != TASK_FREE && info.parent == TaskId()) {
        StartDone(task);
        TaskTreeKill(task, true);
        CmdlineMessage(g, "no room for a pane: ", GUI_TERM);
        return COMMAND_FAILED;
    }
    if (pane < 0) {
        return COMMAND_NO_PANE;
    }
    term_tile_shell[pane] = shell;
    FocusSet(g, pane);
    return pane;
}

// Opens path with args (packed when arg_bytes is set) in TERM, split from p, when console windows
// open as TERM (TermOn); shell marks a frame's shell. Returns TermStart's result, or
// TERM_NOT_STARTED when they do not or the arguments do not fit.
static I32 TermOpenAs(class GuiState *g, class Pane *p, U8 *path, U8 *args, U32 arg_bytes, Bool shell)
{
    I32 bytes;

    if (!TermOn(g)) {
        return TERM_NOT_STARTED;
    }
    bytes = TermPack(g, path, args, arg_bytes);
    return bytes < 0 ? TERM_NOT_STARTED : TermStart(g, p, bytes, shell);
}

// TermOpenAs for a program from the command line or a desktop object.
static I32 TermOpen(class GuiState *g, class Pane *p, U8 *path, U8 *args, U32 arg_bytes)
{
    return TermOpenAs(g, p, path, args, arg_bytes, false);
}

// A new pane split from p running SHELL: in TERM (TermOpenAs), or else a text pane; frame for a
// frame's own shell, which also gets a text pane when its TERM ended before a tile was kept for it
// (ruling R17). Returns the pane, or a negative result as TermStart's or PaneSplit's.
static I32 TermShell(class GuiState *g, class Pane *p, Bool frame)
{
    I32 pane = TermOpenAs(g, p, NULL, NULL, 0, frame);
    Bool tiled = true;

#ifdef GUI_V2
    tiled = !ON_DESK(g);
#endif
    if (pane == COMMAND_NO_PANE && frame && tiled) {
        "GUI term shell lost\n";
        pane = TERM_NOT_STARTED;
    }
    return pane == TERM_NOT_STARTED ? PaneSplit(g, p, GUI_SHELL, NULL) : pane;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
