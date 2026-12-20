/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The command line (GUI plan G2 Tasks 3 and 4), on row 45: F10 focuses it, characters and
// Backspace edit it, and Return runs it (commands.HC), adds it to the history (history.HC) and
// gives the focus back to the focused pane. Return and Backspace act as characters: the desktop
// sends them as U+000A and U+0008 too, after their key events, so each is seen once. Tab
// completes (complete.HC), and Up and Down walk the history, as key presses. A key's release goes
// where its press went, so the release of the Return that ran a command never reaches the pane.
// A command's message, such as not found: NAME, shows while the line is empty and unfocused.
// Without the bottom rows (rows_gone) the line is the Run box (runbox.HC), which F10 opens and
// Return or Escape closes, and a message shows in the bar for a few seconds, or in the open box.

#define CMDLINE_RETURN 10u
#define CMDLINE_ENTER 13u
#define CMDLINE_BACKSPACE 8u
#define CMDLINE_DELETE 127u
#define CMDLINE_PRESSED 0x10000u
#define CMDLINE_TAB 43u
#define CMDLINE_DOWN 81u
#define CMDLINE_UP 82u
#define CMDLINE_ESCAPE 27u
#define CMDLINE_ESCAPE_KEY 41u
#define CMDLINE_SCANCODES 512u // GUI_KEY_WORDS words of bits

static U32 cmdline_eat; // the character of a key that closed the Run box, which it takes, or 0

// Shows text, then name, as the command line's message.
static U0 CmdlineMessage(class GuiState *g, U8 *text, U8 *name)
{
    I32 length;

    strncpy(g->cmdline_message, text, GUI_CMDLINE_MAX);
    g->cmdline_message[GUI_CMDLINE_MAX] = 0;
    length = strlen(g->cmdline_message);
    strncpy(g->cmdline_message + length, name, GUI_CMDLINE_MAX - length);
    g->cmdline_message[GUI_CMDLINE_MAX] = 0;
    g->message_at = TimeMs();
    g->dirty |= GUI_DIRTY_CMDLINE;
}

// Escape in the Run box: closes it and forgets the line, and where Up and Down had reached.
static U0 CmdlineCancel(class GuiState *g)
{
    g->cmdline[0] = 0;
    g->history_at = g->history_count;
    g->cmdline_message[0] = 0;
    CmdlineFocus(g, false);
}

// Whether a character is the one of the key that closed the Run box, which is taken once. The next
// character forgets it, whichever it is.
static Bool CmdlineEats(U32 c)
{
    U32 want = cmdline_eat;

    cmdline_eat = 0;
    return want && c == want;
}

// Runs the line: it is cleared and unfocused first, so the command may set a message or focus.
// It joins the history afterwards, so save NAME finds the command before it.
static U0 CmdlineRun(class GuiState *g)
{
    U8 line[GUI_CMDLINE_MAX + 1];

    strcpy(line, g->cmdline);
    g->cmdline[0] = 0;
    g->cmdline_focus = false;
    g->dirty |= GUI_DIRTY_CMDLINE;
    CommandRun(g, line);
    HistoryAdd(g, line);
}

// One character typed while the command line has the focus.
static U0 CmdlineChar(class GuiState *g, U32 c)
{
    I32 length = strlen(g->cmdline);

    if (c == CMDLINE_RETURN || c == CMDLINE_ENTER) {
        CmdlineRun(g);
        return;
    }
    if (c == CMDLINE_ESCAPE && rows_gone) {
        CmdlineCancel(g);
        return;
    }
    if (c == CMDLINE_BACKSPACE || c == CMDLINE_DELETE) {
        if (length > 0) {
            g->cmdline[length - 1] = 0;
        }
    } else if (c >= 32 && c < 127 && length < GUI_CMDLINE_MAX) {
        g->cmdline[length] = c;
        g->cmdline[length + 1] = 0;
    } else {
        return;
    }
    g->cmdline_message[0] = 0;
    g->dirty |= GUI_DIRTY_CMDLINE;
}

// Whether the key of a key event was pressed on the command line and not yet released.
static Bool CmdlineHolds(class GuiState *g, U32 event)
{
    U32 key = event & 0xFFFFu;

    return key < CMDLINE_SCANCODES && (g->cmdline_keys[key >> 5] >> (key & 31u) & 1u) != 0;
}

// A key event for the command line: a press while it has the focus, or the release of a key
// pressed on it (route.HC). Tab completes, and Up and Down walk the history.
static U0 CmdlineKey(class GuiState *g, U32 event)
{
    U8 out[GUI_CMDLINE_MAX + 1];
    U32 key = event & 0xFFFFu;

    if (key >= CMDLINE_SCANCODES) {
        return;
    }
    if (!(event & CMDLINE_PRESSED)) {
        g->cmdline_keys[key >> 5] &= ~(1u << (key & 31u));
        return;
    }
    g->cmdline_keys[key >> 5] |= 1u << (key & 31u);
    if (key == CMDLINE_ESCAPE_KEY && rows_gone) {
        CmdlineCancel(g);
        cmdline_eat = CMDLINE_ESCAPE;
    } else if (key == CMDLINE_TAB && Complete(g, g->cmdline, strlen(g->cmdline), out) >= 0) {
        strcpy(g->cmdline, out);
        g->cmdline_message[0] = 0;
        g->dirty |= GUI_DIRTY_CMDLINE;
    } else if (key == CMDLINE_UP) {
        HistoryRecall(g, -1);
    } else if (key == CMDLINE_DOWN) {
        HistoryRecall(g, 1);
    }
}

// Row 45: the message, or a prompt and the text, with the cursor after it while focused.
static U0 CmdlineDraw(class Theme *t, class GuiState *g)
{
    I32 x;

    RowClear(t->bar_text, t->cmdline);
#ifdef GUI_V2
    if (ON_DESK(g) && FolderHint(g)) {
        RowPut(GUI_CMDLINE_ROW);
        return;
    }
#endif
    if (!g->cmdline_focus && !g->cmdline[0] && g->cmdline_message[0]) {
        RowText(1, g->cmdline_message, t->bar_text, t->cmdline, false);
    } else {
        x = RowText(0, " > ", t->bar_text, t->cmdline, false);
        x = RowText(x, g->cmdline, t->bar_text, t->cmdline, false);
        if (g->cmdline_focus && x < GUI_COLUMNS) {
            chrome_row[x] = ScreenCell(CHROME_SPACE, t->cmdline, t->cursor, 0);
        }
    }
#ifdef GUI_V2
    if (ON_DESK(g) && !g->cmdline_focus && !g->cmdline[0] && !g->cmdline_message[0]) {
        RowText(3, "F10 Command    F11 Next window    F9 Switch workspace", t->bar_text, t->cmdline, false);
        RowText(72, "Drag title to move   [#] Resize   [_] Hide   [+] Zoom", t->bar_text, t->cmdline, false);
    }
#endif
    RowPut(GUI_CMDLINE_ROW);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
