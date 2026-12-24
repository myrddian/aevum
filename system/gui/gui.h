/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The GUI session program's shared declarations (GUI plan G2, ADR 0028 with Amendment 1). The
// program is one program object and one translation unit: gui.HC includes config.HC, theme.HC,
// chrome.HC, pane_ink.HC, pane.HC, text_pane.HC, bench.HC, pixel_pane.HC, scene_pane.HC,
// icons.HC, border.HC, look.HC, fullscreen.HC, layout.HC, frame.HC, route.HC, doc.HC,
// cmdline.HC, complete.HC, history.HC, saved.HC and commands.HC, so every function is static. A global
// function would be exported into the system symbol table and clash with a program that defines
// the same name (TaskRun refuses duplicates). Theme types are in theme.h.
#ifndef GUI_H
#define GUI_H

#include <aevum.h>
#include "../libgui/protocol.h"
#ifdef GUI_V2
#include <aevum_draw.h>
#include "desktop_protocol.h"
#else
#include <aevum_gfx.h>
#endif
#include <kernel.h>
#include <stdlib.h>
#include <string.h>

// The screen: 1024 x 768 in buffered mode, glyph-plane cells of 8 x 16, so 128 x 48 cells. Row 0
// is the frame bar, rows 1 to 44 hold the panes, and rows 45, 46 and 47 are the command line, the
// mouse-documentation line and the who line. The V2 display has no bottom rows (rows_gone): its
// panes reach row 47, the command line is the Run box and messages show in the bar (runbox.HC),
// and only DESKTOP keeps a row, its taskbar on row 47 (desktop.HC).
#define LOOK_LARGE_FONT 256 // the set's first glyph in 16 x 16 glyphs of 32 bytes: byte 8,192
#define ICON_SIZE 16    // pixels, at 2x
#define ICON_BITMAPS 16 // the icons a theme can show: later ones are never drawn
#define ICON_STRIDE 4   // bytes a bitmap row: 2 are used, and the allocator rounds to 4

#define GUI_WIDTH 1024
#define GUI_HEIGHT 768
#define GUI_CELL_W 8
#define GUI_CELL_H 16
#define GUI_COLUMNS 128
#define GUI_ROWS 48
#define GUI_BAR_ROW 0
#define GUI_PANE_TOP 1
#define GUI_PANE_ROWS 44
#define GUI_CMDLINE_ROW 45
#define GUI_DOC_ROW 46
#define GUI_WHO_ROW 47

#define GUI_SHELL "/BIN/SHELL" // what a new pane runs
#define GUI_LOGO "/BIN/LOGO"
#define GUI_TERM "/BIN/TERM" // a LIBKIT program whose window fills a tile (PaneReserve)
#define GUI_ABOUT "/BIN/ABOUT" // the LIBKIT program behind the System corner's About item (single_window.HC)
#define GUI_PROPS "/BIN/PROPS" // a desktop object's Properties window (single_window.HC)
#define GUI_FILES "/BIN/FILES" // the file explorer (files_ipc.HC)
#define GUI_NAME_MAX 40  // a user, theme or frame name, as a FAT name's 40 bytes
#define GUI_PATH_MAX 128
#define GUI_FRAMES_MAX 16

#include "theme.h"

// A frame is a tiled layout of panes (layout.HC): a binary tree of nodes, each a pane or a split
// of its rectangle into two children side by side (a vertical divider) or one above the other (a
// horizontal divider). A split's node number is its divider's number.
#define GUI_NODES_MAX 32
#define NODE_FREE 0
#define NODE_PANE 1
#define NODE_COLUMNS 2 // children side by side
#define NODE_ROWS 3    // children one above the other

class GuiNode {
    I32 kind;
    I32 parent; // or -1 for a frame's root
    I32 a;      // a split's children: a is left or top, b right or bottom
    I32 b;
    I32 pane;   // a pane node's pane
    I32 first;  // a split's first child's width or height in cells
    I32 x;      // the rectangle in cells, from the screen's top left, as last laid out
    I32 y;
    I32 w;
    I32 h;
};

class GuiFrame {
    U8 name[GUI_NAME_MAX + 1];
#ifdef GUI_V2
    Bool desktop;
#endif
    I32 root;  // its tree's root node, or -1 when it has no pane
    I32 focus; // its focused pane, or -1
};

// A text pane (pane.HC, text_pane.HC): a console the GUI owns, with the program started in it, drawn as
// glyph-plane cells inside its rectangle. The rectangle's first cell row is the title strip and
// the console's cells fill the rest. The glyph map is single-buffered (cells show as written, at
// the next scanout), so one shadow serves both draw pages: cells is the console's grid as last
// drawn, two bytes a cell as ConCells copies it, and words the glyph-plane cells drawn from it.
#define GUI_PANES_MAX 16
#define GUI_PATCH_PARTS 4 // separate patches a shared pane keeps for one packed upload
#define PANE_COLUMNS_MAX 128
#define PANE_ROWS_MAX 64

// What a pane shows (GUI plan G2 Task 5): a text console's cells, a pixel console's surface
// (pixel_pane.HC) or a scene the program draws with the leased scene engine (scene_pane.HC).
#define PANE_TEXT 0
#define PANE_PIXELS 1
#define PANE_SCENE 2
#define PANE_SHARED 3
#define PANE_BACKLOG 64 // ordered event words a pixel window's full port can wait for (client_input.HC)

// The kind of pane a command opens, and a pixel pane's surface size in pixels.
class PaneKind {
    I32 kind;
    U32 arg_bytes; // packed arguments when nonzero
    Bool require_task; // refuse the split if TaskRunWith fails
    I32 error;
    I32 w;
    I32 h;
};

class Pane {
    Bool used;     // the slot holds a pane
    I32 frame;     // the frame it is in, and its node in that frame's tree
    I32 node;
    Bool inset;    // text client inside a floating window frame
    Bool focused;  // its title is drawn in inverse video
    Bool resize_deferred; // live resize to perform during raster publication
    Bool resize_pending; // ConResize failed; PaneCheck tries again
    I32 console;   // its console id, made by the GUI
    I32 task;      // the program's task id, or a negative error from TaskRunWith
    U32 launcher;  // sender of GUI_CONSOLE_OPEN, distinct from the program in the pane
    I32 control;   // launch handle, kept alive only by a controlling client
    I32 x;         // the rectangle in pixels, on cell boundaries
    I32 y;
    I32 w;
    I32 h;
    U8 title[GUI_PATH_MAX];
    Bool done;     // the program has ended, with code its exit code
    I32 code;
    Bool title_dirty;
    I32 columns;   // the console's size in cells
    I32 rows;
    const ConHistory *history;
    U32 scroll_serial;
    I32 scroll, thumb, thumb_size;
    U32 changed;   // ConChanged when cells was last read
    I32 top;       // the shadow's row that holds the pane's first row (text_pane.HC)
    U32 inks;      // pane_inks when words were made, 0 while the shadow holds nothing
    I32 cursor_x;  // the cell the cursor is drawn in, or -1
    I32 cursor_y;
    U8 *cells;
    I32 capacity; // shadow cells, including a spare title row
#ifdef GUI_V2
    // The final run of matching packed glyphs in each shadow row, before edge transparency.
    U32 tail[PANE_ROWS_MAX];
    U8 prefix[PANE_ROWS_MAX];
#endif
    U32 *words;
    I32 kind;       // PANE_TEXT, PANE_PIXELS, PANE_SCENE or PANE_SHARED
    U32 motion, release; // coalesced pointer position and pending end of a drag
    U32 backlog[PANE_BACKLOG]; // words posted after the port filled, oldest at backlog_head
    I32 backlog_head, backlog_count;
    Bool close_asked; // the close box asked the client, which has not presented since
    Bool close_queued; // the request's word reached the port or the backlog
    U32 close_at;     // TimeMs when the close box asked
    I32 events;     // a shared pane's client-owned event port
    I32 shared_id;  // handle to both images, unique for the lifetime of this pane
    U8 *shared_base;
    I32 patch[4]; // pending shared damage, merged until the next visible upload
    I32 patch_parts[GUI_PATCH_PARTS * 4]; // the same damage as separate patches, while they fit,
    I32 patch_part_count;                 // or GUI_PATCH_PARTS + 1 once they did not
    Bool shared_dirty; // a new front image awaits its first copy
    Bool drawn;        // the client has sent a draw list (draw_service.HC)
    I32 draw_handle;   // its command allocation, bound by the first list, or 0
    U8 *draw_base;
    I32 draw_held[4];  // damage of the lists of a step not yet ended, held back from patch
    Bool draw_open;    // a step's list on the GPU path continues: its texture is half drawn
    Bool draw_late;    // its open step outlived its hold: shown list by list, holding no frame
    Bool draw_gpu;     // its lists run into its texture, not surface (draw_gpu.HC)
    Bool copy_stale;   // a list has run or been skipped that surface does not have
    Bool expose_pending; // GUI_EVENT_EXPOSE is still to post: a full queue or a loan holds it
    Bool resizable;    // a GUI_OPEN_KIT window on DESKTOP or in a reserved tile, whose images GUI_IMAGES
                       // replaces (surface.HC)
    I32 reserved_task; // a tile kept empty for this task's first GUI_OPEN_KIT window (PaneReserve), or 0
    U32 reserved_at;   // TimeMs when it was kept
    I32 tree_task;     // the desktop-started TERM whose window this is, or 0 (task_tree.HC)
    I32 tree_child;    // that TERM's program, recorded while TERM runs, or 0
    U8 tree_name[TASK_NAME_SIZE]; // the program's task name, to tell a reused id
    I32 least_w, least_h; // a resizable window's least body size
    I32 told_w, told_h;   // the body size its client last heard of
    U32 size_event;       // a resize event word still to post, or 0
    Bool drawable;  // a GUI_OPEN_DRAWABLE window: surface is NULL and only its texture has its image
    U8 *surface;    // a pixel pane's surface, surface_w x surface_h bytes (ConSurface)
    I32 surface_w;
    I32 surface_h;
#ifdef GUI_V2
    Bool hidden, zoomed;
    I32 saved_x, saved_y, saved_w, saved_h;
    CoreResource texture;
    CoreView image; // visible area in the compositor's staging allocation
    U32 image_offset;
    CoreView text_input;     // an input view of texture, a band's backdrop for its lists' text
    CoreResource text_source; // the texture text_input views
    Bool starved;             // a DESKTOP window whose picture VRAM has no room for (pictures.HC)
    U32 smooth_pairs;         // the smooth text pool pairs its texture may show (smooth_text.HC)
#endif
    I32 pages;      // a raster pane's raster passes still to draw in full, one a draw page
    I32 last[4];    // a pixel pane's rectangle copied to the other draw page only: x, y, w, h
    Bool presented; // its raster was drawn in this draw, so the GUI presents
    Bool place;     // a scene pane's composition is to be written (scene_pane.HC)
    I32 icon_pages; // draw pages whose title icon look.HC still draws
    Bool icon_focus; // the focus its title icon was last drawn for
};

// What changed since the last draw: ChromeDraw redraws these parts and clears the bits.
#define GUI_DIRTY_PALETTE 1u
#define GUI_DIRTY_BAR 2u
#define GUI_DIRTY_DESKTOP 4u
#define GUI_DIRTY_CMDLINE 8u
#define GUI_DIRTY_DOC 16u
#define GUI_DIRTY_WHO 32u
#define GUI_DIRTY_ALL 63u
#define GUI_DIRTY_POINTER 64u // the pointer moved: doc.HC finds the item under it again
#define GUI_CMDLINE_MAX 100 // the command line's text in characters
#define GUI_HISTORY_MAX 100 // commands kept in /HOME/<user>/HISTORY.TXT
#define GUI_SAVED_MAX 32    // saved commands, from /HOME/<user>/COMMANDS.TXT
#define GUI_KEY_WORDS 16    // a bit for each of 512 scancodes
#define GUI_HELD_MAX 4      // held full-screen programs, as many as the kernel holds

// A saved command: NAME=command line in COMMANDS.TXT.
class GuiSaved {
    U8 name[GUI_NAME_MAX + 1];
    U8 line[GUI_CMDLINE_MAX + 1];
};
// A buffered page keeps its old contents after a flip, so a raster change is drawn on both pages.
#define GUI_RASTER_PAGES 2

class GuiState {
    U8 user[GUI_NAME_MAX + 1];
    U8 home[GUI_PATH_MAX]; // /HOME/<user>
    class Theme theme;
    class GuiFrame frames[GUI_FRAMES_MAX];
    I32 frame_count;
    I32 frame; // the frame shown
    I32 focus; // the focused pane, or -1 for none
    I32 rescue; // the rescue SHELL's console, or a negative error
    U32 dirty;
    I32 raster_pages; // pages whose raster still needs the chrome fills
    U32 free_kib;
    U32 fps;
    class Pane panes[GUI_PANES_MAX];
    class GuiNode nodes[GUI_NODES_MAX];
    I32 area_columns; // the pane area in cells, under the frame bar: 128 x 44, or BENCH=WxH's
    I32 area_rows;
    Bool cmdline_focus; // typing goes to the command line, not the focused pane
    U8 cmdline[GUI_CMDLINE_MAX + 1];
    U8 cmdline_message[GUI_CMDLINE_MAX + 1]; // shown while the command line is empty
    U32 message_at; // TimeMs when the message was set: in the bar it lapses (runbox.HC)
    U32 cmdline_keys[GUI_KEY_WORDS]; // keys pressed on the command line, whose release it takes
    U8 history[GUI_HISTORY_MAX][GUI_CMDLINE_MAX + 1]; // oldest first
    I32 history_count;
    I32 history_at; // the entry Up and Down have recalled, or history_count for none
    class GuiSaved saved[GUI_SAVED_MAX];
    I32 saved_count;
    I32 pointer_x; // the pointer in pixels
    I32 pointer_y;
    I32 drag;      // the divider being dragged, or -1
    I32 drag_at;   // where the pointer has dragged it, in pixels along its axis
    class PaneKind opening; // the kind of pane the command being run opens (commands.HC)
    Bool presented;    // the last draw presented, which waited for the frame
    Bool large;        // the frame bar shows the large font through the display Copper (look.HC)
    I32 scene_pane;    // the scene pane, which holds the scene lease, or -1
    Bool scene_on;     // the presentation registers place a scene pane's scene
    Bool lent;         // a full-screen program has the screen: no graphics call (fullscreen.HC)
    I32 lent_task;     // the borrower's task id
    Bool reopen;       // the screen is back but graphics are not open again yet: still lent
    Bool reopen_failed; // a reopen failed and was logged
    I32 asking;        // the held program whose End/Keep answer the GUI waits for, or 0
    I32 held[GUI_HELD_MAX]; // kept full-screen programs, which resume ID gives the screen
    I32 held_count;
    Bool bench;       // BENCH= in /SYS/BOOT.CFG: make bench-gui's measurement lines on console 1
    I32 bench_columns; // BENCH=WxH sizes the MAIN pane's console; 0 for the full area
    I32 bench_rows;
    I32 doc_item;  // the item under the pointer the mouse-documentation line describes (doc.HC)
    I32 who_task;  // the focused pane's running task the who line shows, or 0 for none
};

#ifdef GUI_V2
#define DESK_LIMIT 12
#define DESK_NAME "DESKTOP"
#define ON_DESK(g) ((g)->frames[(g)->frame].desktop)
static U0 ObjectRefresh(class GuiState *g);
static U0 TextureRetire(class Pane *p);
static U0 ObjectOpen(class GuiState *g, I32 slot);
static Bool FolderHint(class GuiState *g);
static I32 FolderCreate(class GuiState *g, U8 *name);
static I32 ObjectInspect(class GuiState *g, U8 *id);
static I32 PropsOpen(class GuiState *g, I32 slot);
static Bool MenuEvent(class GuiState *g, U32 event);
static U0 MenuBarDraw(class GuiState *g);
static I32 DeskOpen(class GuiState *g, U8 *path, U8 *args);
static U0 DeskClose(class GuiState *g, I32 slot);
static U0 DeskFocus(class GuiState *g, I32 slot);
static U0 DeskRaise(class GuiState *g, I32 slot);
static U0 DeskToggle(class GuiState *g);
static I32 AboutOpen(class GuiState *g);
static I32 SingleOpen(class GuiState *g, U8 *path, U8 *entry);
static Bool SingleOwns(U8 *path, I32 task);
static I32 FilesOpen(class GuiState *g, U8 *folder);
static U0 DeskCancel();
static I32 DeskHit(class GuiState *g);
static Bool DeskPointer(class GuiState *g, U32 event);
static Bool DragEscape(class GuiState *g, U32 event);
static U0 DeskDrag(class GuiState *g);
static U0 DeskTasks(class GuiState *g);
static U0 DeskTitle(class Pane *p, class Theme *t);
static Bool DeskDraw(class GuiState *g);
static U8 *DeskName(class Pane *p);
static U0 RunNote(class GuiState *g);
static Bool RunPointer(class GuiState *g, U32 event);
static Bool BarNote(I32 end, U32 ink, I32 paper);
static I32 BarNoteWidth();
static U0 SysCornerDraw(class GuiState *g);
#define SYS_GEAR_X 996 // the System corner's gear button, three cells wide from half into cell 124
#define SYS_GEAR_W 24
static I32 SurfaceLeastW(class Pane *p);
static I32 SurfaceLeastH(class Pane *p);
static U0 SurfaceResized(class Pane *p);
#endif

// surface.HC, menu_service.HC and draw_service.HC
static I32 SurfaceRequest(class GuiState *g, KMessage *msg);
static I32 DrawRequest(class GuiState *g, KMessage *msg);
static U0 SurfaceFlush(class GuiState *g);
static I32 MenuSet(class GuiState *g, KMessage *msg);

// registry.HC
static U0 RegistryEvent(class GuiState *g, KMessage *msg);
static U0 RegistryRefresh();

// pixmap.HC
static I32 PixmapRequest(class GuiState *g, KMessage *msg);
static U0 PixmapsEnd(I32 owner);
static U0 PixmapsTheme(class GuiState *g);

// chrome.HC and doc.HC
static I32 AreaRows();
static I32 TaskRow();
static U0 ChromeDraw(class Theme *t, class GuiState *g);
static U0 WhoCheck(class GuiState *g);
static U0 DocDraw(class Theme *t, class GuiState *g);
static U0 DocCheck(class GuiState *g);

// icons.HC and look.HC
static I32 IconFind(class Theme *t, U8 *name);
static I32 IconOfFrame(class Theme *t, class GuiFrame *f);
static I32 IconOfPane(class Theme *t, class Pane *p);
static U0 LookError(U8 *what, I32 status);

// launcher.HC
static I32 LaunchLogo(class GuiState *g);
static Bool LogoClient(I32 task);

// pane_ink.HC
static U0 TextPaneInks(class Theme *t);

// pane.HC
static I32 PaneOpen(class Pane *p, I32 number, U8 *path, U8 *args, I32 x, I32 y, I32 w, I32 h,
                    class PaneKind *kind);
static U0 PaneMove(class Pane *p, I32 number, I32 x, I32 y, I32 w, I32 h);
static U0 PaneEnd(class Pane *p, I32 number);
static Bool PaneReserveEnded(class Pane *p);
static U0 PaneCheck(class Pane *p, I32 number);

// text_pane.HC
static U0 TextPaneDraw(class Pane *p, class Theme *t, I32 force);

// pixel_pane.HC, scene_pane.HC and fullscreen.HC
static U0 PixelPaneDraw(class Pane *p, class Theme *t);
static U0 FullscreenEvent(class GuiState *g, U32 event);

// layout.HC
static I32 PaneSplit(class GuiState *g, class Pane *p, U8 *path, U8 *args);
static I32 PaneReserve(class GuiState *g, class Pane *p, I32 task);
static U0 PaneClose(class GuiState *g, I32 pane);
static U0 PaneResize(class GuiState *g, I32 divider, I32 pixels);

// frame.HC
static U0 FrameSwitch(class GuiState *g, U8 *name);
static U0 FrameNext(class GuiState *g);

// route.HC
static U0 FocusSet(class GuiState *g, I32 pane);
static U0 RouteEvent(class GuiState *g, U32 event);
static U0 RouteFrame(class GuiState *g);

// ranges.HC
static Bool SessionHolds(I32 handle);
static Bool PaneHolds(class GuiState *g, I32 handle);
static Bool RangeHeld(class GuiState *g, I32 handle);

// cmdline.HC
static U0 CmdlineChar(class GuiState *g, U32 c);
static U0 CmdlineKey(class GuiState *g, U32 event);
static Bool CmdlineHolds(class GuiState *g, U32 event);
static U0 CmdlineDraw(class Theme *t, class GuiState *g);
static U0 CmdlineMessage(class GuiState *g, U8 *text, U8 *name);
static Bool CmdlineEats(U32 c);

// complete.HC
static I32 Complete(class GuiState *g, U8 *line, I32 cursor, U8 *out);
static U8 CompleteLower(U8 c);
static Bool CompleteSame(U8 *a, U8 *b, I32 length);

// history.HC
static U0 HistoryLoad(class GuiState *g);
static U0 HistoryAdd(class GuiState *g, U8 *line);
static U8 *HistoryLast(class GuiState *g);
static U0 HistoryRecall(class GuiState *g, I32 step);

// saved.HC
static U0 SavedLoad(class GuiState *g);
static class GuiSaved *SavedFind(class GuiState *g, U8 *name);
static I32 CommandSave(class GuiState *g, U8 *args);
static I32 CommandForget(class GuiState *g, U8 *args);

// commands.HC: CommandRun's results besides a new pane's number.
#define COMMAND_NO_PANE -1   // it ran and opened no pane
#define COMMAND_NOT_FOUND -2 // no built-in, saved command or program has the name
#define COMMAND_FAILED -3    // a usage error, or the pane could not be opened
static I32 CommandRun(class GuiState *g, U8 *line);
static U8 *CommandWords(U8 *line, U8 **args);
static Bool CommandProgram(class GuiState *g, U8 *name, U8 *path);
static I32 CommandOpen(class GuiState *g, U8 *path, U8 *args);
static U8 *CommandBuiltin(I32 i);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
