/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

static I32 Clamp(I32 value, I32 min, I32 max)
{
    return value < min ? min : value > max ? max : value;
}

static U0 Mixer(I32 key)
{
    if (key == ',' || key == '.') {
        low = Clamp(low + (key == ',' ? -12 : 12), 36, 72);
        pitch = Clamp(pitch, low, low + KEYS - 1);
        return;
    }
    Remember();
    if (key == 'W') {
        song.wave[track] = (song.wave[track] + 1) % 4;
    } else if (key == 'M') {
        song.muted ^= 1 << track;
    } else if (key == '-' || key == '+' || key == '=') {
        song.bpm = Clamp(song.bpm + (key == '-' ? -5 : 5), 40, 240);
    } else if (key == '[' || key == ']') {
        Stop();
        song.bars = Clamp(song.bars + (key == '[' ? -1 : 1), 1, BARS);
        bar = Clamp(bar, 0, song.bars - 1);
    } else {
        song.level[track] = Clamp(song.level[track] + (key == '<' ? -1 : 1), 0, 15);
    }
    notice = "MIX";
}

static Bool transport_only;

static Bool Command(I32 key)
{
    if (key >= 'a' && key <= 'z') {
        key -= 32;
    }
    dragging = false;
    if (key == 'Q') {
        if (confirm || !memcmp(&song, &saved, sizeof(song))) {
            return false;
        }
        confirm = true;
        notice = "S SAVE   Q DISCARD";
        return true;
    }
    confirm = false;
    if (key == ' ' || key == 27) {
        transport_only = true;
        if (playing || key == 27) {
            Stop();
        } else {
            Stop();
            bar = 0;
            position = 0;
            playing = true;
            notice = "PLAYING";
        }
    } else if (key == 'Z' || key == 'Y') {
        Undo(key == 'Y');
    } else if (key == 'S') {
        Save();
    } else if (key == 'C' || key == 'X') {
        CopyBar(key == 'X');
    } else if (key == 'V') {
        PasteBar();
    } else if (key >= '1' && key <= '4') {
        track = key - '1';
        notice = "TRACK SELECTED";
    } else if (key == 8 || key == 127) {
        DeleteNote();
    } else if (key == 10 || key == 13) {
        StartNote();
        cursor = (cursor + 1) % STEPS;
    } else if (key && key < 128 && strchr("WM-+=[]<>.,", key)) {
        Mixer(key);
    }
    return true;
}

static U0 SelectBar(I32 index)
{
    Stop();
    if (index >= song.bars) {
        Remember();
        song.bars = index + 1;
    }
    bar = index;
    notice = "BAR SELECTED";
}

static U0 Click(I32 button)
{
    confirm = false;
    dragging = false;
    if (mx < 4 || mx >= 484) {
        return;
    }
    I32 col = (mx - 4) / 60;
    if (my >= GRID_Y && my < GRID_Y + ROW * KEYS && mx < GRID_X + STEPS * COL) {
        pitch = low + KEYS - 1 - (my - GRID_Y) / ROW;
        if (mx < GRID_X) {
            Hear(pitch);
            return;
        }
        cursor = (mx - GRID_X) / COL;
        if (button == 1) {
            StartNote();
            dragging = true;
        } else if (button == 3) {
            DeleteNote();
        }
    } else if (button == 1 && my >= 6 && my < 32) {
        if (col != 6) {
            Command(col == 1 ? 27 : "  ZYS- +"[col]);
        }
    } else if (button == 1 && my >= 40 && my < 72) {
        Command('1' + col / 2);
    } else if (button == 1 && my >= 78 && my < 104) {
        if (col != 2 && col != 6) {
            Command("W< >M, ."[col]);
        }
    } else if (button == 1 && my >= 532 && my < 558) {
        if (col < BARS) {
            SelectBar(col);
        } else {
            Command("[]CV"[col - BARS]);
        }
    }
}

static Bool Input(U32 e, Bool *dirty)
{
    transport_only = false;
    static U32 ctrl;
    U32 type = e >> 24;
    I32 scan = e & 65535;
    Bool down = (e & 65536) != 0;
    if (type == 2) {
        mx = e & 1023;
        my = (e >> 10) & 1023;
        if (dragging) {
            PaintNote(Clamp((mx - GRID_X) / COL, 0, STEPS - 1));
            *dirty = true;
        }
        return true;
    }
    if (type == 3 && !down && (e & 255) == 1) {
        dragging = false;
    } else if (type == 3 && down) {
        Click(e & 255);
        *dirty = true;
    } else if (type == 1 && (scan == 224 || scan == 228)) {
        U32 bit = scan == 224 ? 1 : 2;
        ctrl = down ? ctrl | bit : ctrl & ~bit;
    } else if (type == 1 && down && scan >= 79 && scan <= 82) {
        cursor = Clamp(cursor + (scan == 79) - (scan == 80), 0, STEPS - 1);
        pitch = Clamp(pitch + (scan == 82) - (scan == 81), low, low + KEYS - 1);
        *dirty = true;
    } else if (type == 1 && down && (scan == 76 || scan == 41)) {
        *dirty = true;
        return Command(scan == 76 ? 127 : 27);
    } else if (type == 1 && down && ctrl && scan >= 4 && scan <= 29) {
        *dirty = true;
        return Command('A' + scan - 4);
    } else if (type == 7 && !ctrl) {
        *dirty = true;
        return Command(e & 0x1fffff);
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
