/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The GUI clipboard holds the editable command without its prompt. Paste is one
// edit. Never treat a clipboard newline as a request to execute a command.
#include <cons32_gui.h>

static U0 PasteDraft(class EditableLine *edit)
{
    U8 bytes[LINE_MAX];
    I32 n = gui_clip_read(GUI_CLIP_TEXT, bytes, LINE_MAX - edit->length);
    I32 old = edit->length;
    I32 at = edit->caret;

    if (n <= 0) {
        return;
    }
    for (I32 i = 0; i < n; i++) {
        if (bytes[i] == '\n' || bytes[i] == '\r' || bytes[i] == '\t') {
            bytes[i] = ' ';
        } else if (bytes[i] < ' ' || bytes[i] > '~') {
            return;
        }
    }
    SyncEdit(edit);
    memmove(edit->text + at + n, edit->text + at, old - at + 1);
    memcpy(edit->text + at, bytes, n);
    edit->length += n;
    edit->caret += n;
    DrawEdit(edit, edit->prefix + at, old);
}

static Bool ClipboardKey(class EditableLine *edit, U32 event, U32 *control)
{
    U32 key = event & 0xFFFFu;
    Bool down = (event & KEY_PRESS) != 0;
    GuiClipPart part;

    if (key == 224 || key == 228) {
        U32 bit = key == 224 ? 1u : 2u;
        *control = down ? *control | bit : *control & ~bit;
        return true;
    }
    if (!*control || !down) {
        return false;
    }
    if (key == 25) { // V
        PasteDraft(edit);
        return true;
    }
    if (key != 6 && key != 27) { // C or X
        return false;
    }
    part.type = GUI_CLIP_TEXT;
    part.data = edit->text;
    part.size = edit->length;
    if (edit->length > 0 && gui_clip_copy(&part, 1) == 0 && key == 27) {
        SyncEdit(edit);
        edit->length = 0;
        edit->caret = 0;
        edit->text[0] = 0;
        DrawEdit(edit, edit->prefix, part.size);
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
