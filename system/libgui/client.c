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
    if (w->draw > 0) {
        ShmClose(w->draw);
    }
    PortClose(w->events);
    memset(w, 0, sizeof(*w));
}

static bool closed(GuiWindow *w)
{
    return *(volatile uint32_t *)w->base != 0;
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

/* A fresh zeroed range holding the closed flag and two images, mapped. Returns the handle or a
 * negative KERR. */
static int32_t share(int32_t width, int32_t height, uint8_t **base)
{
    uint32_t bytes = GUI_HEADER_BYTES + 2 * width * height;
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

/* Makes the events port and the images. The caller then names both in its request. */
static int32_t attach(GuiWindow *w, int32_t width, int32_t height)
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
    int32_t handle = share(width, height, &w->base);
    if (handle < 0) {
        detach(w);
        return handle;
    }
    w->handle = handle;
    return 0;
}

static int32_t opened(GuiWindow *w, int32_t width, int32_t height, uint32_t op, const void *payload,
                      uint32_t bytes)
{
    int32_t status = request(w, op, payload, bytes, true);
    if (status != 0) {
        detach(w);
        return status;
    }
    use_images(w, width, height);
    return 0;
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
    int32_t status = attach(w, width, height);
    if (status != 0) {
        return status;
    }
    request.events = w->events;
    request.handle = w->handle;
    request.width = width;
    request.height = height;
    strcpy(request.title, title);
    return opened(w, width, height, GUI_OPEN, &request, sizeof request);
}

int32_t gui_open_kit(GuiWindow *w, const char *title, int32_t width, int32_t height, int32_t min_w,
                     int32_t min_h)
{
    GuiOpenKit request = {0};
    if (!w || w->base || !title_ok(title) || !size_ok(width, height, GUI_KIT_H_MAX) || min_w < 4 ||
        min_w > width || min_h < 1 || min_h > height) {
        return KERR_INVALID;
    }
    int32_t status = attach(w, width, height);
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
    return opened(w, width, height, GUI_OPEN_KIT, &request, sizeof request);
}

int32_t gui_resize(GuiWindow *w, int32_t width, int32_t height)
{
    GuiSurface request;
    uint8_t *base;
    if (!w || !w->base || !size_ok(width, height, GUI_KIT_H_MAX)) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    int32_t handle = share(width, height, &base);
    if (handle < 0) {
        return handle;
    }
    request.old_handle = w->handle;
    request.new_handle = handle;
    request.width = width;
    request.height = height;
    int32_t status = call(w, GUI_SURFACE, &request, sizeof request);
    if (status != 0) {
        ShmClose(handle);
        return status;
    }
    ShmClose(w->handle);
    w->handle = handle;
    w->base = base;
    use_images(w, width, height);
    return 0;
}

uint8_t *gui_pixels(GuiWindow *w)
{
    return w && w->base && !closed(w) ? w->base + w->offset : NULL;
}

int32_t gui_present(GuiWindow *w)
{
    if (!w || !w->base) {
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
    if (!w || !w->base || x < 0 || y < 0 || width < 1 || height < 1 ||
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
    if (!w || !w->base || !rects) {
        return KERR_INVALID;
    }
    if (closed(w)) {
        return KERR_NOT_FOUND;
    }
    GuiPatchPair pair = {{w->handle, w->offset, w->width * w->height}, {0}};
    memcpy(pair.rects, rects, sizeof pair.rects);
    return call(w, GUI_PRESENT_RECT, &pair, sizeof pair);
}

/* The command allocation lives as long as the window, through resizes, and gui_close frees it. */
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
    GuiDraw request = {w->handle, w->offset, {w->draw, 0, (uint32_t)count * 4}, flags};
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

/* Only a client that requests control retains the launch page. Its non-reused
 * handle gives the GUI a lifetime check independent of the launcher's task ID. */
int32_t gui_console_open(GuiConsole *out, const char *path, const char *args)
{
    GuiConsoleLaunch *launch;
    KMessage msg = {0};
    if (!path) {
        path = "/BIN/SHELL";
    }
    if ((out && out->control) || path[0] != '/' || strlen(path) >= sizeof launch->path ||
        (args && strlen(args) >= sizeof launch->args)) {
        return KERR_INVALID;
    }
    int32_t service = PortFind(GUI_SERVICE);
    if (service < 0) {
        return service;
    }
    int32_t handle = ShmCreate(sizeof *launch);
    if (handle < 0) {
        return handle;
    }
    launch = ShmMap(handle, 0, sizeof *launch);
    if (!launch) {
        ShmClose(handle);
        return KERR_NOT_FOUND;
    }
    strcpy(launch->path, path);
    if (args) {
        strcpy(launch->args, args);
    }
    msg.type = GUI_CONSOLE_OPEN;
    msg.size = sizeof handle;
    memcpy(msg.data, &handle, sizeof handle);
    int32_t result = gui_ask(service, &msg);
    if (!result) {
        result = (int32_t)msg.type;
    }
    if (!result && msg.size != sizeof(GuiConsole)) {
        result = KERR_INVALID;
    }
    if (result || !out) {
        ShmClose(handle);
    } else {
        memset(launch, 0, sizeof *launch);
        memcpy(out, msg.data, sizeof *out);
        out->service = service;
        out->control = handle;
    }
    return result;
}

static int32_t console_control(const GuiConsole *pane, uint32_t op)
{
    KMessage msg = {0};
    if (!pane || !pane->control || pane->service <= 0) {
        return KERR_INVALID;
    }
    msg.type = op;
    msg.size = sizeof pane->control;
    memcpy(msg.data, &pane->control, msg.size);
    int32_t result = MsgSend(pane->service, &msg, &msg);
    return result ? result : (int32_t)msg.type;
}

int32_t gui_console_focus(const GuiConsole *pane)
{
    return console_control(pane, GUI_CONSOLE_FOCUS);
}

int32_t gui_console_detach(GuiConsole *pane)
{
    if (!pane || pane->control <= 0) {
        return KERR_INVALID;
    }
    int32_t result = ShmClose(pane->control);
    if (!result) {
        memset(pane, 0, sizeof *pane);
    }
    return result;
}

int32_t gui_console_close(GuiConsole *pane)
{
    int32_t result = console_control(pane, GUI_CONSOLE_CLOSE);
    if (!result || result == KERR_NOT_FOUND) {
        gui_console_detach(pane);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
