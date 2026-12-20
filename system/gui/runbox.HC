/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The Run box and the bar's messages, on the V2 display, which has no bottom rows (rows_gone). While
// the command line (cmdline.HC) has the focus it is this box: a card of RUN_ROWS rows centred on the
// screen, which F10 and the Desktop menu's Run... open and Return or Escape closes. On DESKTOP it is
// drawn as the menus' drop-down card (menudrop.HC): a raster face and bevel painted after the page's
// repair, with transparent text cells written over it after the window glyphs each frame. Over a
// tiled frame it is text cells on the face colour, which cover the panes until it closes and the
// frame is drawn again. Its rows are a title, the prompt with the line and the cursor, and the
// message. A message shown while it is closed goes to the bar instead (BarNote), right-aligned
// before the system corner, until the next one or RUN_LAPSE_MS; a desktop object being dragged to a
// folder shows its hint there too (folders.HC).

#define RUN_COLS 64
#define RUN_ROWS 3
#define RUN_COL ((GUI_COLUMNS - RUN_COLS) / 2)
#define RUN_ROW 22
#define RUN_PROMPT 3 // the columns of " > " before the line
#define RUN_LAPSE_MS 5000
#define RUN_NOTE_MAX 64 // the bar's cells a message may take; a longer one loses its tail

static Bool run_shown; // the box is on screen
static Bool run_desk;  // as DESKTOP's card
static Bool run_paint; // its raster card is to be drawn again
static Bool run_held;  // it took a left press, so it takes the release
static U8 bar_note[GUI_CMDLINE_MAX + 1]; // the message the bar shows

static U0 RunRect(CoreRect *r)
{
    r->x = RUN_COL * GUI_CELL_W;
    r->y = RUN_ROW * GUI_CELL_H;
    r->w = RUN_COLS * GUI_CELL_W;
    r->h = RUN_ROWS * GUI_CELL_H;
}

// Whether DESKTOP shows the box's card, which casts the window shadow (shadows.HC), in r.
static Bool RunCard(CoreRect *r)
{
    RunRect(r);
    return run_shown && run_desk;
}

// Before each draw: the box opens with the command line's focus and closes without it. Closing
// repairs what it covered, on DESKTOP its card and shadow in whole cells, as a menu's close does,
// and otherwise the whole tiled frame. A menu that opens closes the box (MenuDropFrom).
static U0 RunCheck(class GuiState *g)
{
    CoreRect r;
    Bool open = rows_gone && g->cmdline_focus;

    if (open == run_shown) {
        return;
    }
    run_shown = open;
    if (open) {
        run_desk = ON_DESK(g);
        run_paint = true;
    } else if (run_desk && ON_DESK(g)) {
        RunRect(&r);
        r.w += GUI_CELL_W;
        r.h += GUI_CELL_H;
        LayoutDamage(r);
    } else {
        g->dirty |= GUI_DIRTY_DESKTOP;
    }
}

// A left press inside the open box, and its release, which the GUI takes so that a click on the box
// keeps it open; a press anywhere else closes it where it lands. Returns whether it took the event.
static Bool RunPointer(class GuiState *g, U32 event)
{
    CoreRect r;
    Bool left = event >> 24 == ROUTE_BUTTON && (event & 0xFFu) == ROUTE_LEFT;

    if (!left) {
        return false;
    }
    if (!(event & ROUTE_PRESSED)) {
        Bool taken = run_held;
        run_held = false;
        return taken;
    }
    RunRect(&r);
    run_held = run_shown && g->cmdline_focus && g->pointer_x >= r.x && g->pointer_x < r.x + r.w &&
           g->pointer_y >= r.y && g->pointer_y < r.y + r.h;
    return run_held;
}

// Whether DESKTOP's card must be painted after this frame's repair: it opened, or the repair
// reaches it (as MenuDropTouched).
static Bool RunTouched(class GuiState *g)
{
    class Damage *d = &pages[draw_page];
    CoreRect r;
    CoreRect hit;

    if (!run_shown || !run_desk) {
        return false;
    }
    RunRect(&r);
    for (I32 i = 0; i < d->count && !run_paint; i++) {
        run_paint = Intersect(r, d->area[i], &hit);
    }
    return run_paint || g->raster_pages > 0 || d->count > DAMAGE_MAX;
}

static U0 RunPaint(class GuiState *g)
{
    CoreRect r;

    RunRect(&r);
    ScreenFill(r.x, r.y, r.w, r.h, g->theme.kit[MENU_BAR]);
    CardBevel(r, g->theme.kit);
    run_paint = false;
}

// The prompt, then as much of the line's end as fits, with the cursor after it, in chrome_row.
static U0 RunLine(class GuiState *g, U32 ink)
{
    I32 room = RUN_COLS - RUN_PROMPT - 2;
    I32 length = strlen(g->cmdline);
    U8 *shown = g->cmdline + (length > room ? length - room : 0);
    I32 x = ArtText(1, "> ", ink);

    x = ArtText(x, shown, ink);
    chrome_row[x] = ScreenCell(CHROME_SPACE, ink, g->theme.kit[MENU_SELECT], 0);
}

// Row i of the box in chrome_row: the title and its keys, the line, or the message.
static U0 RunRow(class GuiState *g, I32 i)
{
    U8 *role = g->theme.kit;
    U8 *keys = "Return runs  Esc closes";

    __builtin_fillw(chrome_row, COMPACT_EMPTY, RUN_COLS);
    if (i == 0) {
        ArtText(1, "Run", role[MENU_INK]);
        ArtText(RUN_COLS - 1 - strlen(keys), keys, role[MENU_DARK]);
    } else if (i == 1) {
        RunLine(g, role[MENU_INK]);
    } else {
        ArtText(1, g->cmdline_message, role[MENU_INK]);
    }
}

// The box's text, written each frame after the panes' cells. Over a tiled frame each transparent
// cell takes the face colour, as there is no card under it.
static U0 RunCells(class GuiState *g)
{
    U32 face = (U32)g->theme.kit[MENU_BAR] << 20;

    if (!run_shown) {
        return;
    }
    for (I32 i = 0; i < RUN_ROWS; i++) {
        RunRow(g, i);
        for (I32 x = 0; x < RUN_COLS && !run_desk; x++) {
            if (chrome_row[x] & COMPACT_TRANSPARENT) {
                chrome_row[x] = (chrome_row[x] & ~(COMPACT_TRANSPARENT | 0x0FF00000u)) | face;
            }
        }
        ScreenCells(RUN_COL, RUN_ROW + i, chrome_row, RUN_COLS);
    }
}

// After a command line change: what the bar shows, nothing while the box is open, the folder hint
// while an object is dragged, else the message. The bar is drawn again only when that changes.
static U0 RunNote(class GuiState *g)
{
    U8 note[GUI_CMDLINE_MAX + 1];

    note[0] = 0;
    if (!g->cmdline_focus && !FolderNote(g, note)) {
        strcpy(note, g->cmdline_message);
    }
    if (strcmp(note, bar_note)) {
        strcpy(bar_note, note);
        g->dirty |= GUI_DIRTY_BAR;
    }
}

// The cells the bar's message takes: all of it, up to RUN_NOTE_MAX, so its start always shows.
static I32 BarNoteWidth()
{
    I32 length = strlen(bar_note);

    return length > RUN_NOTE_MAX ? RUN_NOTE_MAX : length;
}

// The bar's message in chrome_row, ending before column end, over whatever the bar drew there: it
// takes priority over the menu bar's titles (MenuBarEnd) and a frame bar's buttons. It is
// transparent in ink over a raster bar for a negative paper. Returns whether there was one.
static Bool BarNote(I32 end, U32 ink, I32 paper)
{
    I32 length = BarNoteWidth();

    if (!length) {
        return false;
    }
    for (I32 i = 0; i < length; i++) {
        U32 c = bar_note[i];
        chrome_row[end - length + i] = paper < 0 ? ScreenCell(c, ink, 0, 1) : ScreenCell(c, ink, paper, 0);
    }
    return true;
}

// Once a second: a message older than RUN_LAPSE_MS goes.
static U0 RunLapse(class GuiState *g)
{
    if (rows_gone && g->cmdline_message[0] && TimeMs() - g->message_at >= RUN_LAPSE_MS) {
        g->cmdline_message[0] = 0;
        g->dirty |= GUI_DIRTY_CMDLINE;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
