/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Starter animation. Index zero is transparent. The eyes and glint live on
// separate cels so the layer switches are useful as soon as PIXEL opens.
static U0 Starter()
{
    static const U8 *cat[] = {
        "0000000000000000", "0000000000000000", "0011000000011000", "0019100000191000",
        "0018911111981000", "0019999999991000", "0199994949999100", "0199999999999100",
        "0199FFFF9FFF9100", "019FF1F8F1FFF010", "001FFFFFFFFF0111", "0001111111110010",
        "0001999999910190", "0001949994911990", "0001FF111FF11110", "0000110001100000"
    };
    doc.count = 4;
    for (I32 f = 0; f < 4; f++) {
        U8 *body = Cel(f, 0);
        U8 *eyes = Cel(f, 1);
        U8 *spark = Cel(f, 2);
        I32 lift = f == 1 ? 16 : 0;
        doc.ticks[f] = f == 0 ? 7 : 3;
        for (I32 i = 16; i < AREA; i++) {
            const U8 *digit = strchr(digits, cat[i / 16][i % 16]);
            body[i - lift] = digit - digits;
        }
        for (I32 x = 4; x < 12; x += 6) {
            eyes[112 + x - lift] = 1;
            if (f == 3) {
                eyes[113 + x] = 1;
            } else {
                eyes[96 + x - lift] = 1;
            }
        }
        spark[30] = 10;
        if (f == 1 || f == 2) {
            spark[14] = 7;
            spark[29] = 7;
            spark[31] = 7;
            spark[46] = 7;
        }
    }
}

static Bool ReadProject(I32 n)
{
    if (n < 24 || n > sizeof(doc) || FileRead(path, (U8 *)&doc, n) != n) {
        return false;
    }
    if (doc.signature != SIGNATURE || (SIDE != 8 && SIDE != 16 && SIDE != 32) ||
        doc.count < 1 || doc.count > FRAMES || doc.shown < 0 || doc.shown > 7 || n != ProjectSize()) {
        return false;
    }
    for (I32 f = 0; f < doc.count; f++) {
        if (!doc.ticks[f] || doc.ticks[f] > 20) {
            return false;
        }
    }
    for (I32 i = 0; i < doc.count * STRIDE; i++) {
        if (doc.data[i] > 15) {
            return false;
        }
    }
    return true;
}

static Bool ReadLegacy(I32 n)
{
    class Image image;
    U8 text[272];
    if (n <= 0 || n > sizeof(text) || FileRead(path, text, n) != n ||
        !Decode(&image, text, n) || image.w != 16 || image.h != 16) {
        return false;
    }
    memcpy(doc.data, image.cells, AREA);
    return true;
}

static Bool Load(Bool example, const U8 *size)
{
    KFileStat stat;
    I32 result = FileStat(path, &stat);
    const U8 *ext = strrchr(path, '.');
    legacy = ext && (ext[1] == 'p' || ext[1] == 'P') &&
             (ext[2] == 'x' || ext[2] == 'X') && !ext[3];
    doc.signature = SIGNATURE;
    doc.shown = legacy ? 1 : 7;
    doc.count = 1;
    doc.ticks[0] = 3;
    SIDE = 16;
    if (size) {
        if (legacy || result != KERR_NOT_FOUND) {
            return false;
        }
        SIDE = !strcmp(size, "8") ? 8 : !strcmp(size, "32") ? 32 : 16;
        if (SIDE == 16 && strcmp(size, "16")) {
            return false;
        }
    }
    if (result == KERR_NOT_FOUND) {
        if (example) {
            Starter();
        }
        return true;
    }
    if (result || stat.is_dir) {
        return false;
    }
    exists = true;
    stamp = stat.stamp;
    return legacy ? ReadLegacy(stat.size) : ReadProject(stat.size);
}

static U0 Save()
{
    KFileStat stat;
    class Image image;
    U8 text[272];
    I32 result = FileStat(path, &stat);
    if (exists ? result != 0 || stat.stamp != stamp : result != KERR_NOT_FOUND) {
        notice = "FILE CHANGED";
        return;
    }
    if (legacy) {
        image.w = SIDE;
        image.h = SIDE;
        memcpy(image.cells, pixels, AREA);
        I32 n = Encode(&image, text);
        text[n++] = '\n';
        result = FileWrite(path, text, n);
    } else {
        result = FileWrite(path, (U8 *)&doc, ProjectSize());
    }
    if (result || FileStat(path, &stat)) {
        notice = "SAVE FAILED";
        return;
    }
    exists = true;
    stamp = stat.stamp;
    saved_revision = revision;
    notice = "SAVED";
}

// Row-major 8x8 tiles. Pack the left pixel into the low nibble for LIBSCENE.
static U8 tiles[FRAMES * MAX_AREA / 2];

static U0 PackFrame(I32 f)
{
    I32 at = f * AREA / 2;
    Flatten(f);
    for (I32 y = 0; y < SIDE; y += 8) {
        for (I32 x = 0; x < SIDE; x += 8) {
            for (I32 v = 0; v < 8; v++) {
                U8 *row = flat[f] + (y + v) * SIDE + x;
                for (I32 u = 0; u < 8; u += 2) {
                    tiles[at++] = row[u] | (row[u + 1] << 4);
                }
            }
        }
    }
}

static U0 Export()
{
    U8 name[256];
    KFileStat stat;
    if (strlen(path) + 5 > sizeof(name)) {
        notice = "PATH TOO LONG";
        return;
    }
    strcpy(name, path);
    strcpy(name + strlen(path), ".TIL");
    I32 result = FileStat(name, &stat);
    if (result == 0 && !confirm_export) {
        confirm_export = true;
        notice = "T AGAIN TO REPLACE .TIL";
        return;
    }
    confirm_export = false;
    if (result && result != KERR_NOT_FOUND) {
        notice = "INVALID EXPORT PATH";
        return;
    }
    for (I32 f = 0; f < doc.count; f++) {
        PackFrame(f);
    }
    notice = FileWrite(name, tiles, doc.count * AREA / 2) ? "EXPORT FAILED" : "EXPORTED .TIL";
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
