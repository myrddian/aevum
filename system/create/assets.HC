/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The first 16 tiles are the map palette. Art banks hold independent animations.
static U8 map_history[16][MAP_W * MAP_H];
static I32 undo_at, undo_count;
static U8 eraser;

static U0 RememberMap()
{
    memcpy(map_history[undo_at], world.map, sizeof(world.map));
    undo_at = (undo_at + 1) % 16;
    if (undo_count < 16) {
        undo_count++;
    }
}

static U0 UndoMap()
{
    if (undo_count) {
        undo_count--;
        undo_at = (undo_at + 15) % 16;
        memcpy(world.map, map_history[undo_at], sizeof(world.map));
        changed = true;
        notice = "STROKE UNDONE";
    }
}

static U0 Pattern(U8 *to, const U8 *s)
{
    for (I32 i = 0; i < 64; i++) {
        const U8 *digit = strchr(hex, s[i]);
        to[i] = digit - hex;
    }
}

static U0 Starter()
{
    static const U8 *rows[] = {
        "11111111111111111111", "10020001000000000401", "10400001001111100001",
        "10011111000000100201", "10600000040000100501", "11100033333000111101",
        "10200033333000000001", "10040033333000400801", "10000000000001111001",
        "10111100011101001001", "10000100500101021001", "10040101110100001001",
        "10800100010000041001", "12000000010040000601", "11111111111111111111"
    };
    world.magic = WORLD_MAGIC;
    for (I32 y = 0; y < MAP_H; y++) {
        for (I32 x = 0; x < MAP_W; x++) {
            world.map[y][x] = rows[y][x] - '0';
        }
    }
    Pattern(world.tiles[0], "1111111111111111111111111111111111111111111111111111111111111111");
    Pattern(world.tiles[1], "666666656DDDDDD56D55D555655555550000000066656665DD55DDD555505550");
    Pattern(world.tiles[2], "1111111111177111117EE81117EEE8811EE88821118882111118211111111111");
    Pattern(world.tiles[3], "1CCCCCC1CC7777CC111CC111111111CCCCCC1111CC77CCCC1111111111111111");
    Pattern(world.tiles[4], "1111111111111111111111111BB11B11113BB311113331111113111111111111");
    Pattern(world.tiles[5], "111111111111111111111111116D111116DD5111155551611111111111111111");
    Pattern(world.tiles[6], "1111111111188111118A8811111881111B131B11113BB3111113111111111111");
    Pattern(world.tiles[7], "111111111119911111A9911119AA991111888111115651111114111111141111");
    Pattern(world.tiles[8], "1111111111188111118788111878888112222221111761111116511111111111");
    Pattern(world.tiles[9], "111111111A99994119A11441191A41411914A14119411A411444444111111111");
    Pattern(world.tiles[10], "11111111111AA11111A99A1111A79A1111A99A1111A94A111114411111111111");
    Pattern(world.tiles[11], "11133111113BB31113BBB331133B3331113B3311111441111114411111111111");
    Pattern(world.tiles[12], "6666666665565565666666666556556566666666655655656666666665565565");
    Pattern(world.tiles[13], "1111111111CCCC111C7777C11C7CCC111C7C711111CCC1111111111111111111");
    Pattern(world.tiles[14], "1111111111166111116776111677776116777761165665611166661111611611");
    Pattern(world.tiles[15], "111111111144441114999941149AA94114466441149669411444444111111111");
    for (I32 i = 0; i < BANKS; i++) {
        world.art[i].side = 8;
    }
    Art *hero = &world.art[0];
    hero->frames = 2;
    hero->duration[0] = 9;
    hero->duration[1] = 4;
    Pattern(hero->pixels[0], "0009900000AAAA000A999990A900009A99070799990000990999999009000090");
    Pattern(hero->pixels[1], "00AAAA000A999990A900009A9907079999000099099999900090090000000000");
}

class SpriteFile {
    U32 magic, side, frames, shown;
    U8 ticks[8], data[24576];
};

static class SpriteFile sprite;
static Art imported;
static Score score;
static U8 packed[4096];

static Bool ReadSprite()
{
    I32 n = FileRead(file, (U8 *)&sprite, sizeof(sprite));
    I32 side = sprite.side;
    if (n < 24 || sprite.magic != 0x31525053u || !sprite.frames || sprite.frames > 8 ||
        (side != 8 && side != 16 && side != 32) || sprite.shown > 7 ||
        n != 24 + side * side * 3 * sprite.frames || !indices(sprite.data, n - 24)) {
        return false;
    }
    imported.frames = sprite.frames;
    imported.side = side;
    for (I32 f = 0; f < sprite.frames; f++) {
        if (!sprite.ticks[f] || sprite.ticks[f] > 20) {
            return false;
        }
        imported.duration[f] = sprite.ticks[f];
        for (I32 l = 0; l < 3; l++) {
            U8 *src = sprite.data + (f * 3 + l) * side * side;
            if (sprite.shown & (1 << l)) {
                for (I32 i = 0; i < side * side; i++) {
                    if (src[i]) {
                        imported.pixels[f][i] = src[i];
                    }
                }
            }
        }
    }
    return true;
}

static U0 Unpack(U8 *to, const U8 *bytes)
{
    for (I32 i = 0; i < 32; i++) {
        to[2 * i] = bytes[i] & 15;
        to[2 * i + 1] = bytes[i] >> 4;
    }
}

// Import an 8x8 SPR animation as consecutive tiles or take packed TIL data.
static Bool Tiles()
{
    I32 n = FileRead(file, packed, sizeof(packed));
    I32 count;
    const U8 *ext = strrchr(file, '.');
    if (ext && Matches(ext, ".TIL") && n > 0 && n <= 512 && n % 32 == 0) {
        count = n / 32;
        if (brush + count > TILES) {
            return false;
        }
        for (I32 i = 0; i < count; i++) {
            Unpack(world.tiles[brush + i], packed + i * 32);
        }
    } else {
        if (!ReadSprite() || imported.side != 8 || brush + imported.frames > TILES) {
            return false;
        }
        for (I32 f = 0; f < imported.frames; f++) {
            memcpy(world.tiles[brush + f], imported.pixels[f], 64);
        }
    }
    return true;
}

static U0 Import(I32 kind)
{
    memset(&imported, 0, sizeof(imported));
    replace_path = true;
    if (kind == 0) {
        if (!Tiles()) {
            notice = "NEED 8X8 SPR OR TIL THAT FITS";
            return;
        }
        notice = "TILES LOADED";
    } else if (kind == 1) {
        if (!ReadSprite()) {
            notice = "NEED PIXEL .SPR";
            return;
        }
        if (!fits(&world, bank, &imported)) {
            notice = "ATLAS FULL   USE FEWER FRAMES";
            return;
        }
        world.art[bank] = imported;
        notice = "SPRITE LOADED";
    } else if (kind == 2) {
        if (!score_load(&score, file)) {
            notice = "NEED MUSIC .MUS";
            return;
        }
        world.song = score;
        notice = "SCORE LOADED";
    } else {
        memset(&world.song, 0, sizeof(world.song));
        notice = "SCORE REMOVED";
    }
    changed = true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
