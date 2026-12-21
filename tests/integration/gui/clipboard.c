/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protocol.h"

#define CUSTOM 0x12345678u

static void publish(void)
{
    uint8_t binary[513];
    GuiClipPart parts[2];
    for (uint32_t i = 0; i < sizeof binary; i++) {
        binary[i] = i;
    }
    parts[0].type = GUI_CLIP_TEXT;
    parts[0].size = 3;
    parts[0].data = "abc";
    parts[1].type = CUSTOM;
    parts[1].size = sizeof binary;
    parts[1].data = binary;
    TaskExit(gui_clip_copy(parts, 2));
}

static int32_t handle(void)
{
    KMessage msg = {0};
    KSharedRange range;
    uint32_t type = CUSTOM;
    msg.type = GUI_CLIP_GET;
    msg.size = sizeof type;
    memcpy(msg.data, &type, sizeof type);
    if (MsgSend(PortFind(GUI_SERVICE), &msg, &msg) || msg.type || msg.size != sizeof range) {
        return -1;
    }
    memcpy(&range, msg.data, sizeof range);
    return range.offset == 3 && range.size == 513 ? range.handle : -1;
}

static bool refused(GuiClipOffer *offer)
{
    KMessage msg = {0};
    msg.type = GUI_CLIP_SET;
    msg.size = sizeof *offer;
    memcpy(msg.data, offer, sizeof *offer);
    return !MsgSend(PortFind(GUI_SERVICE), &msg, &msg) && (int32_t)msg.type == KERR_INVALID;
}

static bool invalid(void)
{
    GuiClipOffer offer = {0};
    offer.handle = ShmCreate(2);
    offer.count = 2;
    offer.formats[0].type = CUSTOM;
    offer.formats[0].size = 1;
    offer.formats[1] = offer.formats[0];
    bool duplicate = refused(&offer);
    offer.formats[1].type = GUI_CLIP_TEXT;
    offer.formats[1].size = 2;
    bool short_object = refused(&offer);
    offer.formats[1].size = 0xffffffffu;
    bool oversized = refused(&offer);
    return offer.handle > 0 && !ShmClose(offer.handle) && duplicate && short_object && oversized;
}

/* gui_clip_read_head copies the first capacity bytes of a longer representation, all of a shorter
 * one, and touches nothing past them. */
static bool read_head(void)
{
    uint8_t data[8];
    memset(data, 77, sizeof data);
    if (gui_clip_read_head(CUSTOM, data, 5) != 5 || data[4] != 4 || data[5] != 77 ||
        gui_clip_read_head(GUI_CLIP_TEXT, data, sizeof data) != 3 || memcmp(data, "abc", 3) || data[3] != 3 ||
        gui_clip_read_head(GUI_CLIP_PXL8, data, sizeof data) != KERR_NOT_FOUND ||
        gui_clip_read_head(CUSTOM, NULL, 4) != KERR_INVALID) {
        return false;
    }
    return gui_clip_read_head(CUSTOM, data, 0) == 0 && data[0] == 'a';
}

static bool read_back(void)
{
    GuiClipFormat formats[GUI_CLIP_MAX];
    uint8_t data[513];
    data[0] = 123;
    if (gui_clip_list(NULL, 0) != 2 || gui_clip_list(formats, 1) != KERR_NO_SPACE ||
        gui_clip_list(formats, GUI_CLIP_MAX) != 2 || formats[0].type != GUI_CLIP_TEXT ||
        formats[0].size != 3 || formats[1].type != CUSTOM || formats[1].size != sizeof data ||
        gui_clip_read(GUI_CLIP_PXL8, NULL, 0) != KERR_NOT_FOUND ||
        gui_clip_read(CUSTOM, NULL, 0) != sizeof data ||
        gui_clip_read(CUSTOM, data, 512) != KERR_NO_SPACE || data[0] != 123 ||
        gui_clip_read(CUSTOM, data, sizeof data) != sizeof data) {
        return false;
    }
    for (uint32_t i = 0; i < sizeof data; i++) {
        if (data[i] != (uint8_t)i) {
            return false;
        }
    }
    return gui_clip_read(GUI_CLIP_TEXT, data, sizeof data) == 3 && !memcmp(data, "abc", 3) && read_head();
}

/* Inspect both representations after the editor has exited. Leave them in place. */
static int selection(void)
{
    uint32_t image[4];
    uint8_t text[9];
    if (gui_clip_list(NULL, 0) != 2 ||
        gui_clip_read(GUI_CLIP_PXL8, image, sizeof image) != sizeof image || image[0] != 4 ||
        image[1] != 2 || image[2] != 0x09090909u || image[3]) {
        return 4;
    }
    return gui_clip_read(GUI_CLIP_TEXT, text, sizeof text) == sizeof text &&
                   !memcmp(text, "9999\n0000", sizeof text)
               ? 0
               : 5;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "selection")) {
        return selection();
    }
    int32_t task = TaskSpawnFn(publish, "publish", TASK_INTERACTIVE, 1);
    if (task < 0 || TaskWait(task) || !invalid() || !read_back()) {
        return 1;
    }
    int32_t first = handle();
    task = TaskSpawnFn(publish, "replace", TASK_INTERACTIVE, 1);
    if (first <= 0 || task < 0 || TaskWait(task) || ShmMap(first, 0, 1)) {
        return 2;
    }
    int32_t second = handle();
    if (second <= 0 || gui_clip_clear() || gui_clip_list(NULL, 0) || ShmMap(second, 0, 1)) {
        return 3;
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
