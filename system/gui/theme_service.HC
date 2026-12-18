/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The theme over gui.v1 (spec/abi/libgui-v1.md): GUI_THEME_GET answers with the toolkit roles and
// the theme stamp, and each switch posts the theme-changed event to every pixel window. The stamp
// starts at 1 and counts the switches, so a client that missed the event still sees the change.

static U32 theme_stamp = 1;

// GUI_THEME_GET, which carries nothing: the reply's data is the 16 role bytes, the stamp, then the
// 16 console colours (textmap).
static I32 ThemeGet(class GuiState *g, KMessage *msg)
{
    if (msg->size != 0) {
        msg->size = 0;
        return KERR_INVALID;
    }
    memcpy(msg->data, g->theme.kit, THEME_KIT_ROLES);
    memcpy(msg->data + THEME_KIT_ROLES, &theme_stamp, sizeof(theme_stamp));
    memcpy(msg->data + GUI_THEME_REPLY_BYTES, g->theme.textmap, GUI_THEME_TEXT);
    msg->size = GUI_THEME_REPLY_TEXT_BYTES;
    return 0;
}

// After a switch: a new stamp, and the event posted once to each pixel window's port. A window
// whose queue is full misses the event; its next GUI_THEME_GET shows the new stamp.
static U0 ThemeBroadcast(class GuiState *g)
{
    KMessage msg;
    class Pane *p;
    I32 i;

    theme_stamp++;
    msg.type = GUI_EVENT_THEME;
    msg.size = 0;
    for (i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->events > 0) {
            MsgSend(p->events, &msg, NULL);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
