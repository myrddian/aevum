/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Input for the global menu bar (route.HC asks first). A left press on a title opens
// its menu and one on the open title closes it; a release over an enabled item chooses it, and a
// press anywhere else closes the menu. Alt with a title's Alt letter opens that menu, and the GUI
// takes that key's press and release and the letter's character; every other Alt combination goes
// to the application. While a menu is open the GUI takes every key and character: Up and Down move,
// Left and Right change menus, Enter chooses and Escape closes, and F9 to F12 close it first. The
// modifier keys always pass. Choosing posts the command to the window only while the window and its
// tree are the ones the menu opened with (Review Focus 2); the Desktop menu and the system corner's
// (syscorner.HC) act in the GUI. While a full-screen program has the screen the GUI sees no input,
// so it forgets the Alt keys and the keys it took then: their releases may never come back. On the
// V2 DESKTOP in a look without the menu bar only the System corner's gear and card take input.

#define MENU_ALT_LEFT 226u
#define MENU_ALT_RIGHT 230u
#define MENU_CTRL_LEFT 224u
#define MENU_GUI_RIGHT 231u
#define MENU_A 4u
#define MENU_Z 29u
#define MENU_ENTER 40u
#define MENU_ESCAPE 41u
#define MENU_RIGHT 79u
#define MENU_LEFT 80u
#define MENU_DOWN 81u
#define MENU_UP 82u
#define MENU_F9 66u

static U32 menu_alt;            // bit 0 the left Alt key is down, bit 1 the right
static U32 menu_held[GUI_KEY_WORDS]; // keys whose press the menu took, so it takes their release
static U32 menu_char;           // the character of a taken key still to take, or 0
static Bool menu_release;       // the menu took a left press, so it takes the release
static Bool menu_right;         // and a right press
static I32 bar_slot = -2;       // the window whose tree the bar shows, and its generation
static U32 bar_gen;

// Whether DESKTOP's bar has the System corner: with the menu bar, or on the V2 display in any look.
static Bool MenuCornerOn(class GuiState *g)
{
    return ON_DESK(g) && (Workstation(&g->theme) || rows_gone) && held_window < 0;
}

static Bool MenuBarOn(class GuiState *g)
{
    return MenuCornerOn(g) && Workstation(&g->theme);
}

// Whether the open menu no longer belongs to what the bar shows: the bar or corner is off, or its
// window lost the focus, closed or sent a new tree. The system corner's belongs to no window.
static Bool MenuStale(class GuiState *g, I32 slot, class MenuTree *t)
{
    if (drop.pane == MENU_SYSTEM) {
        return !MenuCornerOn(g);
    }
    if (drop.pane == MENU_OBJECT) {
        return ObjectMenuStale(g);
    }
    if (!MenuBarOn(g)) {
        return true;
    }
    return slot != drop.pane || t->gen != drop.gen || (slot >= 0 && g->panes[slot].events != drop.events);
}

// Once a frame, and each turn while the screen is lent: closes a stale menu, redraws the bar when
// the tree it shows changed, and while lent forgets the keys held.
static U0 MenuCheck(class GuiState *g)
{
    I32 slot;
    class MenuTree *t;

    if (g->lent) {
        menu_alt = 0;
        memset(menu_held, 0, sizeof(menu_held));
        menu_char = 0;
        menu_release = false;
        menu_right = false;
        drop.open = false;
        return;
    }
    MenuDesktopUpdate(g);
    t = MenuShown(g, &slot);
    if (drop.open && MenuStale(g, slot, t)) {
        MenuDropClose(g);
    }
    if (Workstation(&g->theme) && (slot != bar_slot || t->gen != bar_gen)) {
        bar_slot = slot;
        bar_gen = t->gen;
        g->dirty |= GUI_DIRTY_BAR;
    }
}

static U0 MenuOpenTitle(class GuiState *g, I32 n)
{
    I32 slot;
    I32 start;
    I32 width;

    if (MenuBarButton(g, MenuShown(g, &slot), n, &start, &width)) {
        MenuDropOpen(g, n, start);
    }
}

static U0 MenuArrange(class GuiState *g)
{
    for (I32 z = 0; z < stack_size; z++) {
        I32 slot = stack_order[z];
        class Pane *p = &g->panes[slot];
        if (!p->hidden && !p->zoomed) {
            I32 x = DeskClamp(112 + 32 * z, 0, GUI_WIDTH - p->w);
            I32 y = DeskClamp(32 + 32 * z, GUI_CELL_H, DESK_BOTTOM - p->h);
            DeskMove(p, slot, x, y, p->w, p->h);
        }
    }
}

// Acts on command, an item of the Desktop menu (menu_tree.HC), reusing the command line's code.
// Close Pane on a window goes through its close box (DeskCloseBox), which asks a client that takes
// the close request first, so that unsaved work is not lost; otherwise it is close.
static U0 MenuDesktopChoose(class GuiState *g, I32 command)
{
    if (command == MENU_NEW_SHELL) {
        CommandSplit(g, "");
    } else if (command == MENU_NEW_FRAME) {
        FrameNew(g);
    } else if (command == MENU_CLOSE && g->focus >= 0 && ON_DESK(g)) {
        DeskCloseBox(g, g->focus);
    } else if (command == MENU_CLOSE) {
        CommandClose(g, "");
    } else if (command == MENU_ARRANGE) {
        MenuArrange(g);
    } else if (command == MENU_RUN) {
        CmdlineFocus(g, true);
    } else if (command >= MENU_FRAME && command - MENU_FRAME < g->frame_count) {
        FrameSwitch(g, g->frames[command - MENU_FRAME].name);
    }
}

// Chooses item i of the open menu, which closes it.
static U0 MenuChoose(class GuiState *g, I32 i)
{
    GuiMenuItem *item = MenuDropItem(i);
    I32 command = item->command;
    I32 pane = drop.pane;
    class Pane *p = pane >= 0 ? &g->panes[pane] : NULL;
    Bool current = p && p->used && p->events == drop.events && menu_trees[pane].events == drop.events &&
                   menu_trees[pane].gen == drop.gen;

    MenuDropClose(g);
    if (current) {
        PostOrdered(p, GUI_EVENT_MENU | (command & 0xFFFFFF));
    } else if (pane == MENU_SYSTEM) {
        SysChoose(g, item);
    } else if (pane == MENU_OBJECT) {
        ObjectMenuChoose(g, command);
    } else if (pane < 0) {
        MenuDesktopChoose(g, command);
    }
}

// The next choosable item after the highlighted one in direction step, round the menu.
static U0 MenuStep(class GuiState *g, I32 step)
{
    I32 i = drop.item;

    for (I32 n = 0; n < drop.count; n++) {
        i = i < 0 && step < 0 ? drop.count - 1 : (i + step + drop.count) % drop.count;
        if (MenuDropLive(i)) {
            drop.item = i;
            MenuDropChanged(g);
            return;
        }
    }
}

static U0 MenuHold(U32 key, Bool on)
{
    U32 bit = 1u << (key & 31);
    U32 *word = &menu_held[(key >> 5) & (GUI_KEY_WORDS - 1)];

    *word = on ? *word | bit : *word & ~bit;
}

static Bool MenuHeld(U32 key)
{
    return (menu_held[(key >> 5) & (GUI_KEY_WORDS - 1)] >> (key & 31)) & 1;
}

// A key pressed while a menu is open.
static U0 MenuNavigate(class GuiState *g, U32 key)
{
    I32 slot;
    I32 start;
    I32 width;
    I32 titles = 0;

    while (MenuBarButton(g, MenuShown(g, &slot), titles, &start, &width)) {
        titles++;
    }
    if (key == MENU_DOWN || key == MENU_UP) {
        MenuStep(g, key == MENU_DOWN ? 1 : -1);
    } else if ((key == MENU_LEFT || key == MENU_RIGHT) && titles > 1 && drop.pane > MENU_SYSTEM) {
        MenuOpenTitle(g, (drop.title + (key == MENU_RIGHT ? 1 : titles - 1)) % titles);
    } else if (key == MENU_ENTER && drop.item >= 0 && MenuDropLive(drop.item)) {
        menu_char = '\r';
        MenuChoose(g, drop.item);
    } else if (key == MENU_ENTER || key == MENU_ESCAPE) {
        menu_char = key == MENU_ENTER ? '\r' : 27;
        MenuDropClose(g);
    }
}

// Alt with a letter key: opens the shown title whose Alt letter it is, taking the key and its
// character. Returns whether it opened one.
static Bool MenuAltLetter(class GuiState *g, U32 key)
{
    I32 slot;
    I32 start;
    I32 width;
    class MenuTree *t = MenuShown(g, &slot);
    I32 title = menu_alt && key >= MENU_A && key <= MENU_Z ? MenuMnemonic(t, 'a' + key - MENU_A) : -1;

    if (title < 0 || !MenuBarButton(g, t, title, &start, &width)) {
        return false;
    }
    MenuHold(key, true);
    menu_char = 'a' + key - MENU_A;
    MenuDropOpen(g, title, start);
    return true;
}

static Bool MenuKey(class GuiState *g, U32 event)
{
    U32 key = event & 0xFFFFu;
    Bool pressed = (event & ROUTE_PRESSED) != 0;
    U32 alt = key == MENU_ALT_LEFT ? 1 : (key == MENU_ALT_RIGHT ? 2 : 0);

    if (alt) {
        menu_alt = pressed ? menu_alt | alt : menu_alt & ~alt;
    }
    if (key >= MENU_CTRL_LEFT && key <= MENU_GUI_RIGHT) {
        return false;
    }
    if (!pressed) {
        Bool held = MenuHeld(key);
        MenuHold(key, false);
        return held;
    }
    menu_char = 0;
    if (!drop.open && !MenuCornerOn(g)) {
        return false;
    }
    if (drop.open && key >= MENU_F9 && key <= ROUTE_F12) {
        MenuDropClose(g);
        return false;
    }
    if (drop.open) {
        MenuHold(key, true);
        MenuNavigate(g, key);
        return true;
    }
    return MenuBarOn(g) && MenuAltLetter(g, key);
}

// Takes the character of a key the menu took, and every character while a menu is open.
static Bool MenuChar(class GuiState *g, U32 event)
{
    U32 c = event & 0x1FFFFFu;
    U32 want = menu_char;

    menu_char = 0;
    if (want && (c == want || (c | 0x20) == want || (want == '\r' && c == '\n'))) {
        return true;
    }
    return drop.open;
}

// The item of the open menu under the pointer, or -1.
static I32 MenuItemAt(class GuiState *g)
{
    CoreRect r;

    MenuDropRect(&r);
    if (g->pointer_x < r.x || g->pointer_x >= r.x + r.w || g->pointer_y < r.y || g->pointer_y >= r.y + r.h) {
        return -1;
    }
    return drop.tall ? PopupItemAt(g->pointer_y - r.y) : (g->pointer_y - r.y) / GUI_CELL_H;
}

// Motion while a menu is open: the highlight follows the pointer, and over another title that menu
// opens.
static U0 MenuHover(class GuiState *g)
{
    I32 i = MenuItemAt(g);
    Bool bar = g->pointer_y < GUI_CELL_H && MenuBarOn(g) && drop.pane != MENU_OBJECT;
    I32 title = bar ? MenuBarHit(g, g->pointer_x) : -1;

    if (title >= 0 && title != drop.title) {
        MenuOpenTitle(g, title);
        return;
    }
    if (i >= 0 && !MenuDropLive(i)) {
        i = -1;
    }
    if (i >= 0 && i != drop.item) {
        drop.item = i;
        MenuDropChanged(g);
    }
}

// A left press: on a title or the gear it opens that menu, or closes it when it is the open one; on
// an item it waits for the release; anywhere else it closes the open menu. The GUI takes every
// press on the menu bar, but beside a frame bar's buttons only presses on the gear. Returns whether
// the GUI takes it.
static Bool MenuPress(class GuiState *g)
{
    Bool bar = g->pointer_y < GUI_CELL_H;
    Bool titles = MenuBarOn(g); // else only the System corner, beside a frame bar's buttons
    I32 title = bar && titles ? MenuBarHit(g, g->pointer_x) : -1;
    Bool gear = bar && MenuCornerOn(g) && SysGearHit(g->pointer_x);
    Bool shown = drop.open && (gear ? drop.pane == MENU_SYSTEM : title >= 0 && title == drop.title);

    if (shown) {
        MenuDropClose(g);
    } else if (gear) {
        SysOpen(g);
    } else if (title >= 0) {
        MenuOpenTitle(g, title);
    } else if (drop.open && MenuItemAt(g) < 0) {
        MenuDropClose(g);
    } else if (!drop.open && (!bar || !titles)) {
        return false;
    }
    menu_release = true;
    return true;
}

// A right press closes the open menu, unless it is on it, and on a desktop object opens that object's
// menu. A press the menus take keeps its release too. Returns whether they take it.
static Bool MenuRight(class GuiState *g, Bool pressed)
{
    Bool taken = drop.open || menu_right;

    if (!pressed) {
        menu_right = false;
        return taken;
    }
    if (drop.open && MenuItemAt(g) < 0) {
        MenuDropClose(g);
    }
    if (!drop.open) {
        taken = ObjectMenuPress(g) || taken;
    }
    menu_right = taken;
    return taken;
}

static Bool MenuPointer(class GuiState *g, U32 event)
{
    Bool left = (event & 0xFFu) == ROUTE_LEFT;

    if (event >> 24 == ROUTE_MOTION) {
        if (!drop.open) {
            return false;
        }
        g->pointer_x = event & 0x3FFu;
        g->pointer_y = (event >> 10) & 0x3FFu;
        g->dirty |= GUI_DIRTY_POINTER;
        MenuHover(g);
        return true;
    }
    if (left && !(event & ROUTE_PRESSED) && menu_release) {
        I32 i = drop.open ? MenuItemAt(g) : -1;
        menu_release = false;
        if (i >= 0 && MenuDropLive(i)) {
            MenuChoose(g, i);
        }
        return true;
    }
    if (left && (event & ROUTE_PRESSED) && (drop.open || MenuCornerOn(g))) {
        return MenuPress(g);
    }
    if ((event & 0xFFu) == ROUTE_RIGHT && ON_DESK(g)) {
        return MenuRight(g, (event & ROUTE_PRESSED) != 0);
    }
    return drop.open;
}

// One event of console 1, before the other handlers, in every frame so that the Alt keys stay
// known. Off DESKTOP no menu is open and it takes only the release of a key whose press it took.
// Returns whether the menu took the event.
static Bool MenuEvent(class GuiState *g, U32 event)
{
    U32 type = event >> 24;

    if (!ON_DESK(g)) {
        drop.open = false;
        menu_release = false;
        menu_right = false;
    }
    if (type == ROUTE_KEY) {
        return MenuKey(g, event);
    }
    if (type == ROUTE_CHAR) {
        return MenuChar(g, event);
    }
    if (type == ROUTE_MOTION || type == ROUTE_BUTTON) {
        return MenuPointer(g, event);
    }
    return false;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
