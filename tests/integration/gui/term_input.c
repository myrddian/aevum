/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gui.h>
#include <kernel.h>

/* TERM's input probe (tests/integration/gui/term.py term_copy_paste, term_ctrl_c_passes, term_exit):
 * prints hi and READY, then a line for every event its console gets: K and the word of a key, C and
 * the code of a character. The character p prints the clipboard's text as CLIP, its length and the
 * text, or for a text over 64 bytes CLIP and its length, then HEAD and its first line and TAIL and its
 * last; n prints 50 lines, N00 to N49; q ends the probe with exit code 3. */

#define CLIP_MAX 32768
#define CLIP_SHOWN 64

static char text[CLIP_MAX + 1];

static void clip(void)
{
    int32_t n = gui_clip_read(GUI_CLIP_TEXT, text, CLIP_MAX);
    int32_t last = 0;

    if (n < 0) {
        Print("CLIP error %d\n", n);
        return;
    }
    text[n] = 0;
    if (n <= CLIP_SHOWN) {
        Print("CLIP %d %s\n", n, text);
        return;
    }
    for (int32_t i = 0; i < n; i++) {
        last = text[i] == '\n' ? i + 1 : last;
    }
    Print("CLIP %d\nTAIL %s\n", n, text + last);
    for (int32_t i = 0; i < n; i++) {
        text[i] = text[i] == '\n' ? 0 : text[i];
    }
    Print("HEAD %s\n", text);
}

int main(void)
{
    Print("hi\nREADY\n");
    for (;;) {
        int32_t e = GetEvent();
        int32_t type = (int32_t)((uint32_t)e >> 24);
        int32_t code = e & 0xFFFFFF;
        if (type == 1) {
            Print("K %x\n", e);
        } else if (type == 7) {
            Print("C %d\n", code);
            if (code == 'q') {
                return 3;
            }
            if (code == 'p') {
                clip();
            }
            for (int32_t i = 0; code == 'n' && i < 50; i++) {
                Print("N%c%c\n", '0' + i / 10, '0' + i % 10);
            }
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
