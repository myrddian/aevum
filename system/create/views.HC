/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The document registry. Each open document is a record, in tab order, naming its kind, its part
// of the project and the pane (0, or 1 when the documents are split) whose Tabs shows it. A view
// keeps no state of its own: the project's buffers hold it, so a view object can be made again
// whenever its pane is rebuilt, which is how a document moves to the other pane.
#define VIEW_CODE 0
#define VIEW_MAP 1
#define VIEW_SPRITES 2
#define VIEW_TILES 3
#define VIEW_MUSIC 4
#define VIEWS_MAX 12

class Doc {
    I32 kind, index, pane;
};

static class Doc docs[VIEWS_MAX];
static I32 doc_count;
static KitObject *panes[2];
static Bool split_on;
static I32 active_pane;
static I32 chosen[2] = {-1, -1}; // the selected document of each pane, as ViewKey

// Says, while an event is handled, that it changed nothing on screen (kit_damage of nothing), so
// that the window does not redraw everything for it.
static U0 Unchanged()
{
    KitRect none;
    none.x = 0;
    none.y = 0;
    none.w = 0;
    none.h = 0;
    kit_damage(none);
}

static I32 ViewKey(I32 kind, I32 index)
{
    return kind * 4 + index;
}

static U0 ViewTitle(I32 kind, I32 index, U8 *out)
{
    static const U8 *titles[] = {"", "Map", "Sprites 0", "Tiles", "Music"};
    strcpy(out, kind == VIEW_CODE ? code_path : titles[kind]);
    if (kind == VIEW_SPRITES) {
        out[8] = '0' + index;
    }
}

// The code document's CodeView, the map's MapView, or the ArtView of Sprites, Tiles or Music,
// whose command is the document's ViewKey.
static KitObject *ViewMake(I32 kind, I32 index)
{
    if (kind == VIEW_CODE) {
        return kit_create("CodeView", NULL, NULL, 0);
    }
    if (kind == VIEW_MAP) {
        return kit_create("MapView", NULL, NULL, 0);
    }
    return kit_create("ArtView", NULL, NULL, ViewKey(kind, index));
}

static I32 ViewFind(I32 kind, I32 index)
{
    for (I32 i = 0; i < doc_count; i++) {
        if (docs[i].kind == kind && docs[i].index == index) {
            return i;
        }
    }
    return -1;
}

// The position of a document's tab in its pane.
static I32 ViewTab(I32 slot)
{
    I32 tab = 0;
    for (I32 i = 0; i < slot; i++) {
        tab += docs[i].pane == docs[slot].pane;
    }
    return tab;
}

// The document at tab of pane, or -1.
static I32 ViewAt(I32 pane, I32 tab)
{
    for (I32 i = 0; i < doc_count; i++) {
        if (docs[i].pane == pane && tab-- == 0) {
            return i;
        }
    }
    return -1;
}

// The selected document of the active pane, or -1.
static I32 ViewActive()
{
    KitValue v;
    KitObject *tabs = panes[active_pane];

    if (!tabs || kit_get(tabs, KIT_PROP_SELECTED, &v)) {
        return -1;
    }
    return ViewAt(active_pane, v.number);
}

// A document became the shown one in its pane. Sprites and Tiles pick the import's target.
static U0 ViewChosen(I32 slot)
{
    if (slot < 0) {
        return;
    }
    active_pane = docs[slot].pane;
    chosen[active_pane] = ViewKey(docs[slot].kind, docs[slot].index);
    if (docs[slot].kind == VIEW_SPRITES) {
        bank = docs[slot].index;
    }
}

static Bool ViewAdd(I32 slot)
{
    U8 title[24];
    KitObject *view = ViewMake(docs[slot].kind, docs[slot].index);

    ViewTitle(docs[slot].kind, docs[slot].index, title);
    if (!view || kit_tabs_add(panes[docs[slot].pane], title, view, true) < 0) {
        kit_destroy(view);
        return false;
    }
    return true;
}

I32 ViewOpen(I32 kind, I32 index)
{
    I32 slot = ViewFind(kind, index);

    if (slot < 0) {
        if (doc_count == VIEWS_MAX || !panes[0]) {
            return -1;
        }
        slot = doc_count;
        docs[slot].kind = kind;
        docs[slot].index = index;
        docs[slot].pane = split_on ? active_pane : 0;
        if (!ViewAdd(slot)) {
            return -1;
        }
        doc_count++;
    }
    kit_tabs_select(panes[docs[slot].pane], ViewTab(slot));
    ViewChosen(slot);
    return slot;
}

// Takes the record out before the Tabs removes the tab, whose KIT_SELECTED for the tab that
// takes its place must find the records as they now are.
U0 ViewClose(I32 slot)
{
    I32 pane = docs[slot].pane;
    I32 tab = ViewTab(slot);

    doc_count--;
    for (I32 i = slot; i < doc_count; i++) {
        docs[i] = docs[i + 1];
    }
    kit_tabs_remove(panes[pane], tab);
}

// Fills the documents area again from the records: one Tabs, or a Split of two when split, each
// showing the document it last showed.
static KitObject *ViewPanes(KitNotify notify)
{
    I32 count = split_on ? 2 : 1;

    panes[1] = NULL;
    for (I32 p = 0; p < count; p++) {
        panes[p] = kit_create("Tabs", notify, NULL, p);
    }
    for (I32 i = 0; i < doc_count; i++) {
        if (!ViewAdd(i)) {
            docs[i].pane = 0;
        }
    }
    for (I32 i = 0; i < doc_count; i++) {
        if (ViewKey(docs[i].kind, docs[i].index) == chosen[docs[i].pane]) {
            kit_tabs_select(panes[docs[i].pane], ViewTab(i));
        }
    }
    if (!split_on) {
        return panes[0];
    }
    KitObject *both = kit_create("Split", NULL, NULL, 0);
    kit_split_set(both, panes[0], panes[1], false, 500);
    return both;
}

// Moves the record to the end so that its tab follows the other pane's tabs.
static U0 ViewMove(I32 slot, I32 pane)
{
    class Doc moved = docs[slot];

    for (I32 i = slot; i + 1 < doc_count; i++) {
        docs[i] = docs[i + 1];
    }
    moved.pane = pane;
    docs[doc_count - 1] = moved;
    chosen[pane] = ViewKey(moved.kind, moved.index);
}

// Splitting moves the selected document to the second Tabs; unsplitting brings every document
// back to the first. The studio rebuilds its layout afterwards.
U0 ViewSplit()
{
    if (split_on) {
        for (I32 i = 0; i < doc_count; i++) {
            docs[i].pane = 0;
        }
        split_on = false;
        active_pane = 0;
        return;
    }
    active_pane = 0;
    I32 slot = ViewActive();
    if (slot >= 0) {
        ViewMove(slot, 1);
        chosen[0] = doc_count > 1 ? ViewKey(docs[0].kind, docs[0].index) : -1;
    }
    split_on = true;
    active_pane = 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
