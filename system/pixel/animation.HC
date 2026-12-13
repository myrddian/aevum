/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Each frame owns three cels. Keep flattened previews outside the undo history.
static U8 *Cel(I32 f, I32 l)
{
    return doc.data + (f * LAYERS + l) * AREA;
}

static U0 Flatten(I32 f)
{
    U8 *out = flat[f];
    memset(out, 0, AREA);
    for (I32 l = 0; l < LAYERS; l++) {
        if (doc.shown & (1 << l)) {
            U8 *src = Cel(f, l);
            if (l == 0) {
                memcpy(out, src, AREA);
            } else {
                for (I32 i = 0; i < AREA; i++) {
                    if (src[i]) {
                        out[i] = src[i];
                    }
                }
            }
        }
    }
}

static U0 Refresh()
{
    pixels = Cel(frame, layer);
    for (I32 f = 0; f < doc.count; f++) {
        Flatten(f);
    }
}

static U0 FocusCel(I32 f, I32 l)
{
    if (!playing && frame < doc.count) {
        Flatten(frame);
    }
    frame = f;
    layer = l;
    pixels = Cel(f, l);
    dragging = false;
    memset(&mark, 0, sizeof(mark));
}

static Bool Advance()
{
    if (!playing) {
        return false;
    }
    U32 now = TimeMs();
    if (now - since < doc.ticks[frame] * 50u) {
        return false;
    }
    since = now;
    FocusCel((frame + 1) % doc.count, layer);
    return true;
}

// Revision numbers let the dirty flag follow undo through a save point.
class SnapshotData {
    class Project project;
    I32 f, l;
    U32 version;
};

static class SnapshotData history[HISTORY];
static class SnapshotData swap;
static I32 cursor, undo_count, redo_count;

static I32 ProjectSize()
{
    return sizeof(doc) - sizeof(doc.data) + STRIDE * doc.count;
}

static U0 StoreState(class SnapshotData *to)
{
    memcpy(&to->project, &doc, ProjectSize());
    to->f = frame;
    to->l = layer;
    to->version = revision;
}

static U0 Snapshot()
{
    StoreState(&history[cursor]);
    revision = ++sequence;
    cursor = (cursor + 1) % HISTORY;
    if (undo_count < HISTORY) {
        undo_count++;
    }
    redo_count = 0;
}

static U0 Tool(I32 next)
{
    memset(&mark, 0, sizeof(mark));
    tool = next;
    dragging = false;
    notice = "READY";
}

static U0 History(Bool redo)
{
    if (redo ? !redo_count : !undo_count) {
        notice = redo ? "NOTHING TO REDO" : "NOTHING TO UNDO";
        return;
    }
    if (!redo) {
        cursor = (cursor + HISTORY - 1) % HISTORY;
    }
    class SnapshotData *at = &history[cursor];
    StoreState(&swap);
    memcpy(&doc, &at->project, sizeof(doc));
    FocusCel(at->f, at->l);
    revision = at->version;
    memcpy(at, &swap, sizeof(swap));
    if (redo) {
        cursor = (cursor + 1) % HISTORY;
    }
    undo_count += redo ? 1 : -1;
    redo_count += redo ? -1 : 1;
    Refresh();
    notice = redo ? "REDO" : "UNDO";
}

static U0 InsertFrame(Bool duplicate)
{
    if (doc.count == FRAMES) {
        notice = "TIMELINE FULL";
        return;
    }
    Snapshot();
    I32 at = frame + 1;
    I32 n = doc.count - at;
    U8 *dest = Cel(at, 0);
    if (n) {
        memmove(dest + STRIDE, dest, STRIDE * n);
        memmove(doc.ticks + at + 1, doc.ticks + at, n);
    }
    if (duplicate) {
        memcpy(dest, Cel(frame, 0), STRIDE);
    } else {
        memset(dest, 0, STRIDE);
    }
    doc.ticks[at] = doc.ticks[frame];
    doc.count++;
    FocusCel(at, layer);
    Refresh();
    notice = duplicate ? "DUPLICATED" : "BLANK FRAME";
}

static U0 DeleteFrame()
{
    if (doc.count == 1) {
        notice = "KEEP ONE FRAME";
        return;
    }
    Snapshot();
    I32 n = doc.count - frame - 1;
    if (n) {
        memmove(Cel(frame, 0), Cel(frame + 1, 0), n * STRIDE);
        memmove(doc.ticks + frame, doc.ticks + frame + 1, n);
    }
    doc.count--;
    doc.ticks[doc.count] = 0;
    FocusCel(n ? frame : frame - 1, layer);
    Refresh();
    notice = "DELETED FRAME";
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
