/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The object server's class file parser, ClassParse, on the host: the rules of each key and of the
// file as a whole, then every class file named on the command line.
#include <stdio.h>
#include <string.h>

#include <aevum_object.h>

typedef char U8;
typedef int I32;
typedef unsigned int U32;
typedef int Bool;
#define true 1
#define false 0

#include "../../../system/objserv/class_file.HC"

#define HEAD "VERSION=1\nSERVER=desktop\nNAME=X\nICON=files\n"
#define APP "CLASS=x\nVERSION=1\nSERVER=app\nCODE=/SYS/X\n"
#define PROGRAM "CLASS=x\nVERSION=1\nSERVER=program\nNAME=X\nICON=files\nCODE=/BIN/X\n"
#define A15 "aaaaaaaaaaaaaaa"
#define A31 A15 A15 "a"
#define A95 "/" A31 A31 A31 "a"

static const char sprite[] = "CLASS=sprite\nVERSION=1\nNAME=Sprite\nICON=paint\nSERVER=process\n"
                             "CODE=/BIN/PIXEL\nINTERFACES=persist,actions,data,view\nFILES=.SPR,.PX\n";

static int failures;

// ClassParse writes into its text, so each call gets a copy.
static I32 parse(ObjClassInfo *out, const char *text)
{
    char copy[1024];

    snprintf(copy, sizeof(copy), "%s", text);
    memset(out, 0x55, sizeof(*out));
    return ClassParse(out, copy);
}

static void expect(const char *text, I32 want)
{
    static const ObjClassInfo zero;
    ObjClassInfo got;
    I32 result = parse(&got, text);

    if (result != want) {
        printf("FAIL \"%s\": %d, want %d\n", text, result, want);
        failures++;
    } else if (want != 0 && memcmp(&got, &zero, sizeof(got)) != 0) {
        printf("FAIL \"%s\": record not zero\n", text);
        failures++;
    }
}

static void require(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

static void check_sprite(void)
{
    ObjClassInfo got;
    ObjClassInfo other;
    char text[1024];
    int n = 0;

    require(parse(&got, sprite) == 0, "sprite parses");
    require(strcmp(got.name, "sprite") == 0 && got.version == 1, "sprite name and version");
    require(strcmp(got.label, "Sprite") == 0 && strcmp(got.icon, "paint") == 0, "sprite label and icon");
    require(got.server == OBJ_SERVER_PROCESS && got.run == OBJ_RUN_NONE, "sprite server and run");
    require(strcmp(got.code, "/BIN/PIXEL") == 0, "sprite code");
    require(strcmp(got.interfaces, "persist,actions,data,view") == 0, "sprite interfaces");
    require(strcmp(got.files, ".SPR,.PX") == 0, "sprite files");
    for (const char *s = sprite; *s; s++) {
        if (*s == '\n') {
            text[n++] = '\r';
        }
        text[n++] = *s;
    }
    text[n] = 0;
    require(parse(&other, text) == 0 && memcmp(&got, &other, sizeof(got)) == 0, "sprite with CRLF");
    snprintf(text, sizeof(text), "%.*s", (int)strlen(sprite) - 1, sprite);
    require(parse(&other, text) == 0 && memcmp(&got, &other, sizeof(got)) == 0, "sprite without last newline");
    snprintf(text, sizeof(text), "# a comment\n\n   \n%s#\n", sprite);
    require(parse(&other, text) == 0 && memcmp(&got, &other, sizeof(got)) == 0, "comments and blank lines");
    require(parse(&other, "CLASS=x  \nVERSION=1 \r\nSERVER=desktop\nNAME=X \nICON=files\n") == 0 &&
                strcmp(other.name, "x") == 0 && strcmp(other.label, "X") == 0,
            "trailing spaces");
}

static void check_values(void)
{
    ObjClassInfo got;

    require(parse(&got, "CLASS=x\n" HEAD "FILES=.spr,.a1b2c3d\n") == 0 && strcmp(got.files, ".SPR,.A1B2C3D") == 0,
            "files in upper case");
    require(parse(&got, PROGRAM) == 0 && got.run == OBJ_RUN_WINDOW && got.server == OBJ_SERVER_PROGRAM,
            "program without RUN");
    require(parse(&got, PROGRAM "RUN=console\n") == 0 && got.run == OBJ_RUN_CONSOLE, "RUN=console");
    require(parse(&got, PROGRAM "RUN=window\n") == 0 && got.run == OBJ_RUN_WINDOW, "RUN=window");
    require(parse(&got, APP) == 0 && got.server == OBJ_SERVER_APP && got.run == OBJ_RUN_NONE &&
                !got.label[0] && !got.icon[0] && !got.interfaces[0] && !got.files[0],
            "app with its required keys only");
    require(parse(&got, "CLASS=x\n" HEAD) == 0 && got.server == OBJ_SERVER_DESKTOP && !got.code[0],
            "desktop");
    require(parse(&got, "CLASS=x\nVERSION=1\nSERVER=app\nCODE=/SYS/LIB/A..B\n") == 0 &&
                strcmp(got.code, "/SYS/LIB/A..B") == 0,
            "dots inside a name");
    require(parse(&got, "CLASS=x\nVERSION=1\nSERVER=process\nNAME=X\nICON=files\nCODE=/BIN/../BIN/X\n") == 0,
            "another server's path with ..");
    require(parse(&got, "CLASS=" A15 "\nVERSION=65535\nSERVER=program\nNAME=" A31 "\nICON=" A15 "\nCODE=" A95
                        "\nINTERFACES=" A15 "," A15 "," A15 "," A15 "\nFILES=.abcdefg,.abcdefg,.abcdefg,.abc\n") == 0 &&
                got.version == 65535 && strlen(got.name) == 15 && strlen(got.label) == 31 && strlen(got.icon) == 15 &&
                strlen(got.code) == 95 && strlen(got.interfaces) == 63 && strlen(got.files) == 31,
            "longest values");
}

static void check_bad_lines(void)
{
    expect("CLASS=x\nCOLOUR=red\n" HEAD, 2);
    expect("CLASS=x\nCOLOUR\n" HEAD, 2);
    expect("CLASS=x\nCLASS=x\n" HEAD, 2);
    expect("CLASS=x\n CLASS=x\n" HEAD, 2);
    expect("CLASS=" A15 "a\n" HEAD, 1);
    expect("CLASS=a b\n" HEAD, 1);
    expect("CLASS=a,b\n" HEAD, 1);
    expect("CLASS=a/b\n" HEAD, 1);
    expect("CLASS=a\tb\n" HEAD, 1);
    expect("CLASS=\xC3\x86\n" HEAD, 1);
    expect("CLASS=\n" HEAD, 1);
    expect("CLASS=x\nVERSION=0\n", 2);
    expect("CLASS=x\nVERSION=1x\n", 2);
    expect("CLASS=x\nVERSION=65536\n", 2);
    expect("CLASS=x\nVERSION=99999999999\n", 2);
    expect("CLASS=x\nVERSION=\n", 2);
    expect("CLASS=x\nVERSION=1\nVERSION=1\n", 3);
    expect("SERVER=remote\n", 1);
    expect("SERVER=app\nSERVER=app\n", 2);
    expect("NAME=" A31 "a\n", 1);
    expect("NAME=\n", 1);
    expect("NAME=a\nNAME=a\n", 2);
    expect("ICON=" A15 "a\n", 1);
    expect("ICON=a\001\n", 1);
    expect("CODE=BIN/X\n", 1);
    expect("CODE=" A95 "a\n", 1);
    expect("CODE=/a\nCODE=/a\n", 2);
    expect("RUN=shell\n", 1);
    expect("RUN=window\nRUN=window\n", 2);
}

static void check_bad_lists(void)
{
    expect("INTERFACES=\n", 1);
    expect("INTERFACES=View\n", 1);
    expect("INTERFACES=view, props\n", 1);
    expect("INTERFACES=,view\n", 1);
    expect("INTERFACES=view,\n", 1);
    expect("INTERFACES=view,,props\n", 1);
    expect("INTERFACES=" A15 "a\n", 1);
    expect("INTERFACES=" A15 "," A15 "," A15 "," A15 ",a\n", 1);
    expect("INTERFACES=view\nINTERFACES=view\n", 2);
    expect("FILES=\n", 1);
    expect("FILES=SPR\n", 1);
    expect("FILES=.\n", 1);
    expect("FILES=.abcdefgh\n", 1);
    expect("FILES=.a_b\n", 1);
    expect("FILES=.a.b\n", 1);
    expect("FILES=.a,\n", 1);
    expect("FILES=,.a\n", 1);
    expect("FILES=.a, .b\n", 1);
    expect("FILES=.abcdefg,.abcdefg,.abcdefg,.abcd\n", 1);
    expect("FILES=.a\nFILES=.a\n", 2);
}

static void check_bad_files(void)
{
    expect("", -1);
    expect("# nothing\n", -1);
    expect("VERSION=1\nSERVER=desktop\nNAME=X\nICON=files\n", -1);
    expect("CLASS=x\nSERVER=desktop\nNAME=X\nICON=files\n", -1);
    expect("CLASS=x\nVERSION=1\nNAME=X\nICON=files\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=desktop\nICON=files\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=desktop\nNAME=X\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=process\nNAME=X\nICON=files\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=app\n", -1);
    expect("CLASS=x\n" HEAD "CODE=/BIN/X\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=app\nCODE=/BIN/X\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=app\nCODE=/SYSTEM/X\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=process\nNAME=X\nICON=files\nCODE=/BIN/X\nRUN=window\n", -1);
    expect(APP "RUN=console\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=app\nCODE=/SYS/../BIN/X\n", -1);
    expect("CLASS=x\nVERSION=1\nSERVER=app\nCODE=/SYS/LIB/..\n", -1);
}

// A shipped file, within the size the server reads.
static void check_file(const char *path)
{
    char text[OBJ_CLASS_FILE_MAX + 2];
    ObjClassInfo got;
    FILE *file = fopen(path, "rb");
    size_t size = file ? fread(text, 1, OBJ_CLASS_FILE_MAX + 1, file) : 0;
    I32 result;

    if (file) {
        fclose(file);
    }
    if (size == 0 || size > OBJ_CLASS_FILE_MAX || memchr(text, 0, size)) {
        printf("FAIL %s: unreadable, empty, too long or holds a NUL\n", path);
        failures++;
        return;
    }
    text[size] = 0;
    result = ClassParse(&got, text);
    if (result != 0) {
        printf("FAIL %s: %d\n", path, result);
        failures++;
    }
}

int main(int argc, char **argv)
{
    check_sprite();
    check_values();
    check_bad_lines();
    check_bad_lists();
    check_bad_files();
    for (int i = 1; i < argc; i++) {
        check_file(argv[i]);
    }
    if (!failures) {
        printf("ClassParse: the key and file rules and %d class files passed\n", argc - 1);
    }
    return failures != 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
