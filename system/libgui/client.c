/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

static void detach(GuiWindow *w)
{
    if (w->handle > 0) {
        ShmClose(w->handle);
    }
    if (w->draw > 0 && w->draw != w->handle) {
        ShmClose(w->draw);
    }
    PortClose(w->events);
    memset(w, 0, sizeof(*w));
}

static bool closed(const GuiWindow *w)
{
    return *(const volatile uint32_t *)w->base != 0;
}

/* All replies carry one signed status in type. once says the request is one gui_ask is for. */
static int32_t request(GuiWindow *w, uint32_t op, const void *payload, uint32_t bytes, bool once)
{
    KMessage msg = {0};
    msg.type = op;
    msg.size = bytes;
    memcpy(msg.data, payload, bytes);
    int32_t result = once ? gui_ask(w->service, &msg) : MsgSend(w->service, &msg, &msg);
    if (result < 0) {
        return result;
    }
    if (msg.size || (w->server && msg.sender != w->server)) {
        return KERR_INVALID;
    }
    w->server = msg.sender;
    return (int32_t)msg.type;
}

static int32_t call(GuiWindow *w, uint32_t op, const void *payload, uint32_t bytes)
{
    return request(w, op, payload, bytes, false);
}

static bool size_ok(int32_t width, int32_t height, int32_t most_h)
{
    return width >= 4 && width <= 1024 && width % 4 == 0 && height >= 1 && height <= most_h;
}

/* What a window with two images shares: the closed flag and both. */
static uint32_t image_bytes(int32_t width, int32_t height)
{
    return GUI_HEADER_BYTES + 2 * (uint32_t)width * (uint32_t)height;
}

/* A fresh zeroed range, mapped. Returns the handle or a negative KERR. */
static int32_t share(uint32_t bytes, uint8_t **base)
{
    int32_t handle = ShmCreate(bytes);
    if (handle < 0) {
        return handle;
    }
    *base = ShmMap(handle, 0, bytes);
    if (!*base) {
        ShmClose(handle);
        return KERR_NOT_FOUND;
    }
    return handle;
}

/* The client writes image B first while the GUI shows A. */
static void use_images(GuiWindow *w, int32_t width, int32_t height)
{
    w->width = width;
    w->height = height;
    w->offset = GUI_HEADER_BYTES + width * height;
}

/* Makes the events port and a shared range of bytes. The caller then names both in its request. */
static int32_t attach(GuiWindow *w, uint32_t bytes)
{
    char name[PORT_NAME_SIZE];
    int32_t service = PortFind(GUI_SERVICE);
    if (service < 0) {
        return service;
    }
    gui_mailbox(name, TaskId());
    int32_t events = PortCreate(name);
    if (events < 0) {
        return events;
    }
    w->service = service;
    w->events = events;
    int32_t handle = share(bytes, &w->base);
    if (handle < 0) {
        detach(w);
        return handle;
    }
    w->handle = handle;
    return 0;
}

static int32_t opened(GuiWindow *w, uint32_t op, const void *payload, uint32_t bytes)
{
    int32_t status = request(w, op, payload, bytes, true);
    if (status != 0) {
        detach(w);
    }
    return status;
}

static bool title_ok(const char *title)
{
    return title && *title && strlen(title) < GUI_TITLE_BYTES;
}

int32_t gui_open(GuiWindow *w, const char *title, int32_t width, int32_t height)
{
    GuiOpenRequest request = {0};
    if (!w || w->base || !title_ok(title) || !size_ok(width, height, 768)) {
        return KERR_INVALID;
    }
    int32_t status = attach(w, image_bytes(width, height));
    if (status != 0) {
        return status;
    }
    request.events = w->events;
    request.handle = w->handle;
    request.width = width;
    request.height = height;
    strcpy(request.title, title);
    status = opened(w, GUI_OPEN, &request, sizeof request);
    if (status == 0) {
        use_images(w, width, height);
    }
    return status;
}

static int32_t open_resizable(GuiWindow *w, const char *title, int32_t width, int32_t height, int32_t min_w,
                              int32_t min_h, uint32_t op)
{
    GuiOpenKit request = {0};
    if (!w || w->base || !title_ok(title) || !size_ok(width, height, GUI_KIT_H_MAX) || min_w < 4 ||
        min_w > width || min_h < 1 || min_h > height) {
        return KERR_INVALID;
    }
    int32_t status = attach(w, op == GUI_OPEN_KIT ? image_bytes(width, height) : GUI_DRAWABLE_BYTES);
    if (status != 0) {
        return status;
    }
    request.events = w->events;
    request.handle = w->handle;
    request.width = (uint16_t)width;
    request.height = (uint16_t)height;
    request.min_w = (uint16_t)min_w;
    request.min_h = (uint16_t)min_h;
    strcpy(request.title, title);
    return opened(w, op, &request, sizeof request);
}

int32_t gui_open_kit(GuiWindow *w, const char *title, int32_t width, int32_t height, int32_t min_w,
                     int32_t min_h)
{
    int32_t status = open_resizable(w, title, width, height, min_w, min_h, GUI_OPEN_KIT);
    if (status == 0) {
        use_images(w, width, height);
    }
    return status;
}

/* The window's one range holds its command allocation too. An offset of 0 says it has no images. */
int32_t gui_open_drawable(GuiWindow *w, const char *title, int32_t width, int32_t height, int32_t min_w,
                          int32_t min_h)
{
    int32_t status = open_resizable(w, title, width, height, min_w, min_h, GUI_OPEN_DRAWABLE);
    if (status == 0) {
        w->width = width;
        w->height = height;
        w->draw = w->handle;
        w->draw_base = w->base + GUI_DRAWABLE_LIST;
    }
    return status;
}

/* Moves the window to a fresh range of images. One without images had its commands in the old one. */
static int32_t replace(GuiWindow *w, int32_t width, int32_t height)
{
    uint8_t *base;
    int32_t handle = share(image_bytes(width, height), &base);
    if (handle < 0) {
        return handle;
    }
    GuiImages request = {w->handle, handle, width, height};
    int32_t status = call(w, GUI_IMAGES, &request, sizeof request);
    if (status != 0) {
        ShmClose(handle);
        return status;
    }
    ShmClose(w->handle);
    if (w->draw == w->handle) {
        w->draw = 0;
        w->draw_base = NULL;
    }
    w->handle = handle;
    w->base = base;
    use_images(w, width, height);
    return 0;
}

int32_t gui_resize(GuiWindow *w, int32_t width, int32_t height)
{
    if (!w || !w->base || !size_ok(width, height, GUI_KIT_H_MAX)) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    if (w->offset) {
        return replace(w, width, height);
    }
    GuiImages request = {w->handle, 0, width, height};
    int32_t status = call(w, GUI_IMAGES, &request, sizeof request);
    if (status == 0) {
        w->width = width;
        w->height = height;
    }
    return status;
}

int32_t gui_use_pixels(GuiWindow *w)
{
    if (!gui_alive(w)) {
        return w && w->base ? KERR_NOT_FOUND : KERR_INVALID;
    }
    return w->offset ? 0 : replace(w, w->width, w->height);
}

bool gui_alive(const GuiWindow *w)
{
    return w && w->base && !closed(w);
}

uint8_t *gui_pixels(GuiWindow *w)
{
    return gui_alive(w) && w->offset ? w->base + w->offset : NULL;
}

int32_t gui_present(GuiWindow *w)
{
    if (!w || !w->base || !w->offset) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    KSharedRange range;
    range.handle = w->handle;
    range.offset = w->offset;
    range.size = w->width * w->height;
    int32_t result = call(w, GUI_PRESENT, &range, sizeof range);
    if (result == 0) {
        w->offset = GUI_HEADER_BYTES + (w->offset == GUI_HEADER_BYTES ? range.size : 0);
    }
    return result;
}

int32_t gui_present_rect(GuiWindow *w, int32_t x, int32_t y, int32_t width, int32_t height)
{
    if (!w || !w->base || !w->offset || x < 0 || y < 0 || width < 1 || height < 1 ||
        x > w->width - width || y > w->height - height) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    GuiPatch patch = {{w->handle, w->offset, w->width * w->height}, x, y, width, height};
    return call(w, GUI_PRESENT_RECT, &patch, sizeof patch);
}

int32_t gui_present_pair(GuiWindow *w, const int32_t *rects)
{
    if (!w || !w->base || !w->offset || !rects) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    GuiPatchPair pair = {{w->handle, w->offset, w->width * w->height}, {0}};
    memcpy(pair.rects, rects, sizeof pair.rects);
    return call(w, GUI_PRESENT_RECT, &pair, sizeof pair);
}

/* A window without images opened with its command allocation. Any other's is made here, lives as long
 * as the window, through resizes, and is freed by gui_close. */
static int32_t draw_buffer(GuiWindow *w)
{
    if (w->draw) {
        return 0;
    }
    int32_t handle = ShmCreate(GUI_DRAW_BYTES);
    if (handle < 0) {
        return handle;
    }
    w->draw_base = ShmMap(handle, 0, GUI_DRAW_BYTES);
    if (!w->draw_base) {
        ShmClose(handle);
        return KERR_NOT_FOUND;
    }
    w->draw = handle;
    return 0;
}

int32_t gui_draw(GuiWindow *w, const uint32_t *words, int32_t count, bool continues)
{
    if (!w || !w->base || count < 0 || count > (int32_t)(GUI_DRAW_BYTES / 4) || (count && !words)) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    int32_t status = draw_buffer(w);
    if (status != 0) {
        return status;
    }
    memcpy(w->draw_base, words, (uint32_t)count * 4);
    uint32_t flags = continues ? GUI_DRAW_CONTINUES : 0;
    uint32_t at = w->offset ? 0 : GUI_DRAWABLE_LIST;
    GuiDraw request = {w->handle, w->offset, {w->draw, at, (uint32_t)count * 4}, flags};
    return call(w, GUI_DRAW, &request, sizeof request);
}

int32_t gui_poll(GuiWindow *w, uint32_t *event)
{
    KMessage msg;
    if (!w || !w->base || !event) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    int32_t result = MsgReceive(w->events, &msg, MSG_POLL);
    if (result == KERR_BUSY) {
        return PortFind(GUI_SERVICE) == w->service ? 0 : KERR_NOT_FOUND;
    }
    if (result < 0) {
        return result;
    }
    if (msg.sender != w->server || msg.token || msg.size) {
        if (msg.token) {
            msg.type = (uint32_t)KERR_INVALID;
            msg.size = 0;
            MsgReply(msg.token, &msg);
        }
        return KERR_INVALID;
    }
    *event = msg.type;
    return 1;
}

int32_t gui_close(GuiWindow *w)
{
    if (!w || !w->base) {
        return KERR_INVALID;
    }
    int32_t result = closed(w) ? 0 : call(w, GUI_CLOSE, &w->handle, sizeof w->handle);
    if (result == KERR_BUSY) {
        return result;
    }
    detach(w);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
