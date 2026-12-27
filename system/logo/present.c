/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

/* Shows the page. Sending all of it costs far more than drawing it, so only the bands of rows that
 * differ from what is shown are sent. */

#include "present.h"
#include "studio.h"
#include <aevum_gfx.h>

#define ROW_WORDS (WIDTH / 4)
/* A band costs a request of its own, so bands with fewer equal rows than this between them join. */
#define BAND_GAP 12

static uint32_t image[HEIGHT][ROW_WORDS], shown[HEIGHT][ROW_WORDS];
static bool complete; /* shown holds what is on the screen */
/* The rows that the last present changed. Full screen has two pages that take turns, so the page to
 * draw on lacks them. A window has them in the page that is patched. */
static bool changes[HEIGHT];

static const uint32_t palette[16] = {0,        0x1d2b53, 0x7e2553, 0x008751, 0xab5236, 0x5f574f,
                                     0xc2c3c7, 0xfff1e8, 0xff004d, 0xffa300, 0xffec27, 0x00e436,
                                     0x29adff, 0x83769c, 0xff77a8, 0xffccaa};

bool open_screen(void)
{
    if (gfx_open(AEVUM_GFX_BUFFERED_640, 0)) {
        return false;
    }
    for (int i = 0; i < 16; i++) {
        if (gfx_palette_set(i, palette[i])) {
            return false;
        }
    }
    for (int i = 0; i < 2; i++) {
        if (gfx_fill(0, 0, 640, 480, 1) || gfx_present(NULL)) {
            return false;
        }
    }
    ConPointer(1, 1);
    return true;
}

/* WORK maps both the default ink and paper to black. Use shared entries
 * for the window in that case, leaving the desktop's sixteen colours alone. */
static void window_colours(void)
{
    int32_t ink = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_DESKTOP_RGB, 7, 0, 0);
    if (ink >= 0 && ink != DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_DESKTOP_RGB, 0, 0, 0) &&
        ink != DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_DESKTOP_RGB, 1, 0, 0)) {
        return;
    }
    for (int i = 0; i < 16; i++) {
        if (AEVUM_PALETTE[240 + i] != palette[i]) {
            PaletteSet(240 + i, palette[i]);
        }
    }
    uint32_t *pixels = image[0];
    for (int i = 0; i < HEIGHT * ROW_WORDS; i++) {
        pixels[i] |= 0xf0f0f0f0u;
    }
}

static bool row_differs(int row)
{
    const uint32_t *a = image[row], *b = shown[row];
    for (const uint32_t *end = a + ROW_WORDS; a < end; a += 8, b += 8) {
        if ((a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2]) | (a[3] ^ b[3]) | (a[4] ^ b[4]) |
            (a[5] ^ b[5]) | (a[6] ^ b[6]) | (a[7] ^ b[7])) {
            return true;
        }
    }
    return false;
}

/* The next band from *row on, as its first row and its height, or 0 when no more rows are to send. */
static int next_band(const bool *send, int *row)
{
    while (*row < HEIGHT && !send[*row]) {
        ++*row;
    }
    int last = *row;
    for (int i = last + 1; i < HEIGHT && i - last <= BAND_GAP; i++) {
        if (send[i]) {
            last = i;
        }
    }
    return *row < HEIGHT ? last + 1 - *row : 0;
}

/* Full screen: every band goes to the page to draw on, which then shows. */
static int show_screen(const bool *send)
{
    int row = 0, height;
    while ((height = next_band(send, &row)) != 0) {
        if (gfx_raster_copy(80, 16 + row, (const uint8_t *)image[row], WIDTH, WIDTH, height)) {
            return KERR_IO;
        }
        row += height;
    }
    return gfx_present(NULL) ? KERR_IO : 0;
}

/* A window must change all at once, and one message carries two rectangles at most. So the bands
 * after the first are sent as one, with the rows between them. */
static int show_window(GuiWindow *window, const bool *send)
{
    int32_t bands[2][4] = {{0, 0, WIDTH, 0}, {0, 0, WIDTH, 0}};
    int row = 0, height, count = 0;
    uint8_t *page = gui_pixels(window);
    if (!page) {
        return KERR_NOT_FOUND;
    }
    while ((height = next_band(send, &row)) != 0) {
        if (count < 2) {
            bands[count++][1] = row;
        }
        bands[count - 1][3] = row + height - bands[count - 1][1];
        row += height;
    }
    for (int i = 0; i < count; i++) {
        memcpy(page + bands[i][1] * WIDTH, image[bands[i][1]], bands[i][3] * WIDTH);
    }
    if (!complete) {
        return gui_present(window);
    }
    return count == 2 ? gui_present_pair(window, bands[0])
                      : gui_present_rect(window, 0, bands[0][1], WIDTH, bands[0][3]);
}

void present_all(void)
{
    complete = false;
}

/* Marks the rows to send. False when nothing changed: no page is shown then, so changes stay. */
static bool compare(bool *send, bool two_pages)
{
    static bool now[HEIGHT];
    bool any = false;
    for (int row = 0; row < HEIGHT; row++) {
        now[row] = !complete || row_differs(row);
        send[row] = now[row] || (two_pages && changes[row]);
        any |= now[row];
    }
    if (any) {
        memcpy(changes, now, sizeof changes);
    }
    return any;
}

int present(GuiWindow *window)
{
    static bool send[HEIGHT];
    render((uint8_t *)image);
    if (window) {
        window_colours();
    }
    if (!compare(send, !window)) {
        return 0;
    }
    int rc = window ? show_window(window, send) : show_screen(send);
    if (rc) {
        return rc;
    }
    for (int row = 0, height; (height = next_band(send, &row)) != 0; row += height) {
        memcpy(shown[row], image[row], height * WIDTH);
    }
    complete = true;
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
