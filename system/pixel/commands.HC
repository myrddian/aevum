/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The buttons and keyboard share the same commands.
static const U8 *labels[] = {
    "PEN", "ERASE", "FILL", "LINE", "MARK", "FLIP X", "FLIP Y", "SAVE",
    "CUT", "COPY", "PASTE", "UNDO", "REDO", "CLEAR", "ALL", "EXPORT",
    "PLAY", "+FRAME", "DUP", "DELETE", "ONION", "HIDE", "-TIME", "+TIME"
};
static const U8 *shortcuts = "PEFLMHBSXCVZYNAT JDROI-+";
static I32 rows[] = {6, 306, 338};

static U0 AnimationKey(I32 ch)
{
    if (legacy) {
        notice = "USE .SPR FOR ANIMATION";
    } else if (ch == ' ') {
        Flatten(frame);
        playing = !playing && doc.count > 1;
        since = TimeMs();
        notice = playing ? "PLAYING" : doc.count == 1 ? "ADD ANOTHER FRAME" : "PAUSED";
    } else if (ch == 'O') {
        onion = !onion;
        notice = onion ? "PREVIOUS FRAME ON" : "PREVIOUS FRAME OFF";
    } else if (ch == 'D' || ch == 'J') {
        InsertFrame(ch == 'D');
    } else if (ch == 'R') {
        DeleteFrame();
    } else if (ch == '[' || ch == ']') {
        FocusCel((frame + (ch == ']' ? 1 : doc.count - 1)) % doc.count, layer);
        notice = "FRAME";
    } else if (ch == 'I') {
        Snapshot();
        doc.shown ^= 1 << layer;
        Refresh();
        notice = doc.shown & (1 << layer) ? "LAYER SHOWN" : "LAYER HIDDEN";
    } else if (ch == 'K') {
        FocusCel(frame, (layer + 1) % LAYERS);
        notice = "LAYER";
    } else if (ch == '-' || ch == '+' || ch == '=') {
        I32 next = doc.ticks[frame] + (ch == '-' ? -1 : 1);
        if (next > 0 && next <= 20) {
            Snapshot();
            doc.ticks[frame] = next;
            notice = "FRAME TIME";
        }
    }
}

static Bool Command(I32 ch)
{
    if (ch >= 'a' && ch <= 'z') {
        ch -= 32;
    }
    dragging = false;
    if (ch != ' ') {
        playing = false;
    }
    if (ch != 'T') {
        confirm_export = false;
    }
    if (ch == 'Q') {
        if (confirm_quit || revision == saved_revision) {
            return false;
        }
        confirm_quit = true;
        notice = "UNSAVED   S SAVE   Q DISCARD";
        return true;
    }
    confirm_quit = false;
    if (ch >= '0' && ch <= '9') {
        ink = ch - '0';
        Tool('P');
    } else if (ch == 'P' || ch == 'E' || ch == 'F' || ch == 'M' || ch == 'L' || ch == 27) {
        Tool(ch == 27 ? 'P' : ch);
    } else if (ch == 'A') {
        Tool('M');
        mark.w = SIDE;
        mark.h = SIDE;
        notice = "ALL SELECTED";
    } else if (ch == 'Z' || ch == 'Y') {
        History(ch == 'Y');
    } else if (ch == 'S') {
        Save();
    } else if (ch == 'T') {
        Export();
    } else if (ch == 'C') {
        CopyPixels(false);
    } else if (ch == 'X' || ch == 'V' || ch == 'N' || ch == 'H' || ch == 'B') {
        if (!(doc.shown & (1 << layer))) {
            notice = "LAYER HIDDEN";
        } else if (ch == 'X') {
            CopyPixels(true);
        } else if (ch == 'V') {
            PastePixels();
        } else if (ch == 'N') {
            Clear();
        } else {
            Flip(ch == 'H');
        }
    } else {
        AnimationKey(ch);
    }
    return true;
}

static U0 PanelClick()
{
    if (mx >= 4 && mx < 484) {
        I32 col = (mx - 4) / 60;
        for (I32 row = 0; row < 3; row++) {
            if (my >= rows[row] && my < rows[row] + 24 && (mx - 4) % 60 < 56) {
                Command(shortcuts[row * 8 + col]);
                return;
            }
        }
        if (my >= 392 && my < 464 && col < doc.count) {
            playing = false;
            FocusCel(col, layer);
            notice = "FRAME";
        }
    }
    if (mx >= 288 && mx < 476 && my >= 224 && my < 296 && !legacy) {
        playing = false;
        FocusCel(frame, 2 - (my - 224) / 24);
        notice = "LAYER";
        if (mx < 328) {
            Command('I');
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
