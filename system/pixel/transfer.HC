/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// PXL8 carries two little-endian dimensions and row-major indices. The text
// representation is also a complete .PX file for a full-size selection.
class Image {
    U32 w, h;
    U8 cells[MAX_AREA];
};

#define TEXT_BYTES (MAX_AREA + MAX_SIDE)
static Bool exists;
static U32 stamp;

static I32 Encode(class Image *image, U8 *text)
{
    I32 n = 0;
    for (U32 y = 0; y < image->h; y++) {
        if (y) {
            text[n++] = '\n';
        }
        for (U32 x = 0; x < image->w; x++) {
            text[n++] = digits[image->cells[y * image->w + x]];
        }
    }
    return n;
}

static Bool Decode(class Image *image, U8 *text, I32 n)
{
    U32 w = 0;
    image->w = 0;
    image->h = 0;
    for (I32 i = 0; i < n; i++) {
        I32 c = text[i];
        if (c == '\n') {
            if (!w || (image->w && w != image->w)) {
                return false;
            }
            image->w = w;
            image->h++;
            w = 0;
        } else {
            if (c >= 'a' && c <= 'f') {
                c -= 32;
            }
            const U8 *digit = strchr(digits, c);
            if (!c || !digit || w == SIDE || image->h == SIDE) {
                return false;
            }
            image->cells[image->h * image->w + w++] = digit - digits;
        }
    }
    if (w) {
        if (image->w && w != image->w) {
            return false;
        }
        image->w = w;
        image->h++;
    }
    return image->w && image->h;
}

static U0 CopyPixels(Bool cut)
{
    class Image image;
    U8 text[TEXT_BYTES];
    GuiClipPart parts[2];

    image.w = mark.w ? mark.w : SIDE;
    image.h = mark.w ? mark.h : SIDE;
    for (U32 y = 0; y < image.h; y++) {
        memcpy(image.cells + y * image.w, pixels + (mark.y + y) * SIDE + mark.x, image.w);
    }
    parts[0].type = GUI_CLIP_PXL8;
    parts[0].size = 8 + image.w * image.h;
    parts[0].data = &image;
    parts[1].type = GUI_CLIP_TEXT;
    parts[1].size = Encode(&image, text);
    parts[1].data = text;
    if (gui_clip_copy(parts, 2)) {
        notice = "COPY FAILED";
        return;
    }
    if (cut) {
        Clear();
    }
    Tool('P');
    notice = cut ? "CUT" : "COPIED PIXELS + TEXT";
}

static Bool Fetch(class Image *image)
{
    U8 text[TEXT_BYTES];
    I32 n = gui_clip_read(GUI_CLIP_PXL8, image, sizeof(*image));
    if (n == KERR_NOT_FOUND) {
        n = gui_clip_read(GUI_CLIP_TEXT, text, sizeof(text));
        return n > 0 && Decode(image, text, n);
    }
    if (n < 9 || !image->w || image->w > SIDE || !image->h || image->h > SIDE ||
        n != 8 + image->w * image->h) {
        return false;
    }
    for (I32 i = 0; i < n - 8; i++) {
        if (image->cells[i] > 15) {
            return false;
        }
    }
    return true;
}

static U0 PastePixels()
{
    class Image image;
    I32 x = mark.w ? mark.x : cx;
    I32 y = mark.w ? mark.y : cy;

    if (!Fetch(&image)) {
        notice = "NEED PIXELS OR HEX";
        return;
    }
    // Keep the entire rectangle visible, even at the bottom right.
    if (x + image.w > SIDE) {
        x = SIDE - image.w;
    }
    if (y + image.h > SIDE) {
        y = SIDE - image.h;
    }
    Snapshot();
    for (U32 i = 0; i < image.h; i++) {
        memcpy(pixels + (y + i) * SIDE + x, image.cells + i * image.w, image.w);
    }
    Tool('M');
    start_x = x;
    start_y = y;
    Select(x + image.w - 1, y + image.h - 1);
    notice = "PASTED";
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
