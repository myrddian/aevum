/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// A track has a note, a rest, or a continuation in each sixteenth.
#define NOTE_CLIP 0x4e4f5445u

class Change {
    Score data;
    I32 bar, track;
};

static class Change history[HISTORY];
static I32 slot, past, future;
static U8 before[STEPS];

static U8 *Line()
{
    return &song.notes[track][bar * STEPS];
}

static U0 Remember()
{
    history[slot].data = song;
    history[slot].bar = bar;
    history[slot].track = track;
    slot = (slot + 1) % HISTORY;
    if (past < HISTORY) {
        past++;
    }
    future = 0;
}

static U0 Stop()
{
    playing = false;
    preview = 1;
    notice = "STOPPED";
}

static U0 Undo(Bool redo)
{
    if (redo ? !future : !past) {
        notice = "NO MORE HISTORY";
        return;
    }
    Stop();
    if (!redo) {
        slot = (slot + HISTORY - 1) % HISTORY;
    }
    class Change *at = &history[slot];
    Score swap;
    swap = song;
    song = at->data;
    at->data = swap;
    bar = at->bar < song.bars ? at->bar : song.bars - 1;
    track = at->track;
    if (redo) {
        slot = (slot + 1) % HISTORY;
    }
    past += redo ? 1 : -1;
    future += redo ? -1 : 1;
    notice = redo ? "REDO" : "UNDO";
}

static U0 Hear(I32 note)
{
    preview = note;
}

static U0 Erase(U8 *row, I32 at)
{
    while (at && row[at] == HOLD) {
        at--;
    }
    row[at++] = 0;
    while (at < STEPS && row[at] == HOLD) {
        row[at++] = 0;
    }
}

static U0 PaintNote(I32 end)
{
    U8 *row = Line();
    I32 left = anchor < end ? anchor : end;
    I32 right = anchor > end ? anchor : end;
    memcpy(row, before, STEPS);
    for (I32 i = left; i <= right; i++) {
        Erase(row, i);
    }
    row[left] = held_pitch;
    for (I32 i = left + 1; i <= right; i++) {
        row[i] = HOLD;
    }
    cursor = end;
    notice = "NOTE DRAWN";
}

static U0 StartNote()
{
    Remember();
    anchor = cursor;
    held_pitch = pitch;
    memcpy(before, Line(), STEPS);
    PaintNote(cursor);
    Hear(pitch);
}

static U0 DeleteNote()
{
    if (Line()[cursor]) {
        Remember();
        Erase(Line(), cursor);
        notice = "REMOVED";
    }
}

static I32 NoteName(U8 *dst, U8 note)
{
    if (note < 2) {
        dst[0] = note ? '-' : '.';
        return 1;
    }
    const U8 *name = names[note % 12];
    I32 n = strlen(name);
    memcpy(dst, name, n);
    dst[n] = '0' + note / 12 - 1;
    return n + 1;
}

static U0 CopyBar(Bool cut)
{
    U8 text[STEPS * 4];
    GuiClipPart parts[2];
    I32 n = 0;
    for (I32 i = 0; i < STEPS; i++) {
        if (i) {
            text[n++] = ' ';
        }
        n += NoteName(text + n, Line()[i]);
    }
    parts[0].type = NOTE_CLIP;
    parts[0].size = STEPS;
    parts[0].data = Line();
    parts[1].type = GUI_CLIP_TEXT;
    parts[1].size = n;
    parts[1].data = text;
    if (gui_clip_copy(parts, 2)) {
        notice = "COPY FAILED";
        return;
    }
    if (cut) {
        Remember();
        memset(Line(), 0, STEPS);
    }
    notice = cut ? "CUT TRACK BAR" : "COPIED TRACK BAR";
}

static U0 PasteBar()
{
    U8 notes[STEPS];
    if (gui_clip_read(NOTE_CLIP, notes, STEPS) != STEPS || !score_bar_valid(notes)) {
        notice = "NEED NOTE DATA";
        return;
    }
    Remember();
    memcpy(Line(), notes, STEPS);
    notice = "PASTED TRACK BAR";
}

static U0 Save()
{
    KFileStat stat;
    I32 result = FileStat(path, &stat);
    if (exists ? result || stat.stamp != stamp : result != KERR_NOT_FOUND) {
        notice = "FILE CHANGED";
        return;
    }
    if (FileWrite(path, (U8 *)&song, sizeof(song)) || FileStat(path, &stat)) {
        notice = "SAVE FAILED";
        return;
    }
    exists = true;
    stamp = stat.stamp;
    saved = song;
    notice = "SAVED";
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
