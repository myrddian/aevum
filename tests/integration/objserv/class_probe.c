/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "class_probe.h"
#include "protocol.h"

/* The class registry probe (tests/integration/objserv.py, tests/gui/class_bench.py): a console
 * program that takes one verb and prints what came of it, then END. Most verbs use LIBOBJ.
 * server_verbs.c has those from during to refuse, and gui_verbs.c those from gui to ranges.
 *   list           CLASS name server run files for each class, then COUNT and the number
 *   find NAME      FOUND name code, or FIND and the error
 *   rescan         RESCAN and the new number
 *   during         posts a rescan and lists at once: COUNT and the number
 *   overtake       posts a rescan, adds a class once that has listed the folder, then rescans: RESCAN
 *                  and the number, which counts the new class
 *   crowd          CROWD and the new number, once 12 threads that ask for a rescan together have it
 *   absent         two finds of sprite: FIND, the result, and waited or at once
 *   kill           ends the task OBJSERV: KILLED. After it, a word rescan first starts a copy of the
 *                  probe that rescans, and waits until that is waiting for its answer
 *   lose           starts two copies that rescan, the second to wait for the next scan, ends the
 *                  server's scan thread and finds sprite: LOST, then PASS
 *   orphan         starts a copy that rescans and ends it as it waits: ORPHANED
 *   table          TABLE and the generation, count and problem that a watch request returns
 *   watch          PASS and a name for each check of the events posted to a watcher
 *   hold           ends the server and holds all the watch places of the next for 8 seconds: KILLED, once
 *                  more each time that the desktop came first, then PASS
 *   refuse         PASS and a name for each malformed request the server answers KERR_INVALID
 *   gui            the same for the requests that gui.v1 no longer has
 *   pose           serves objects.v1 falsely where there is no server: PASS and a name for each check of
 *                  how the desktop takes an unasked, a bad and an unended list
 *   late           serves objects.v1 falsely, at a port that is full at first, after a refresh that found
 *                  no server: PASS and a name for each check of what the desktop posts and holds
 *   handles        serves objects.v1 falsely where there is no server, and names ranges that the desktop
 *                  holds in its requests (handle_verbs.c): PASS and a name for each it refuses
 *   ranges         RANGES and the number of shared ranges that nobody holds
 *   add NAME FILE  writes a valid program class called NAME to /SYS/CLASSES/FILE: ADDED. A third
 *                  word is its FILES
 *   fill N         writes N classes z00, z01 and so on: FILLED
 *   clear          deletes every file in the folder, then the folder: CLEARED
 *   block          writes a file in the missing folder's place: BLOCKED
 *   time NAME      EDGES n for one rescan, then EDGES n for one find of NAME */

#define CLASS_DIR "/SYS/CLASSES"
#define LIST_BYTES 8192

static ObjClassInfo classes[OBJ_CLASSES_MAX];
static char listing[LIST_BYTES];

static void list(void)
{
    int32_t count = obj_class_list(0, 0);

    if (count > 0 && obj_class_list(classes, count - 1) != KERR_NO_SPACE) {
        Print("FAIL capacity\n");
    }
    count = obj_class_list(classes, OBJ_CLASSES_MAX);
    for (int32_t i = 0; i < count; i++) {
        Print("CLASS %s %u %u %s\n", classes[i].name, classes[i].server, classes[i].run, classes[i].files);
    }
    Print("COUNT %d\n", count);
}

static void find(const char *name)
{
    ObjClassInfo info;
    int32_t result = obj_class_find(name, &info);

    if (result) {
        Print("FIND %d\n", result);
    } else {
        Print("FOUND %s %s\n", info.name, info.code);
    }
}

bool add(const char *name, const char *file, const char *suffixes)
{
    char path[64];
    char text[OBJ_CLASS_FILE_MAX];
    int32_t result;

    strcpy(text, "CLASS=");
    strcat(text, name);
    strcat(text, "\nVERSION=1\nNAME=Document\nICON=file\nSERVER=program\nRUN=console\nCODE=/BIN/EMACS\n");
    if (suffixes) {
        strcat(text, "FILES=");
        strcat(text, suffixes);
        strcat(text, "\n");
    }
    strcpy(path, CLASS_DIR "/");
    strcat(path, file);
    result = FileWrite(path, (uint8_t *)text, strlen(text));
    if (result < 0) {
        Print("FAIL write %s %d\n", path, result);
    }
    return result >= 0;
}

static void fill(int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        char name[4] = {'z', '0' + i / 10, '0' + i % 10, 0};
        char file[8];

        strcpy(file, name);
        strcat(file, ".CLS");
        if (!add(name, file, 0)) {
            return;
        }
    }
    Print("FILLED\n");
}

/* Each call is timed as its caller sees it, so the wait for the server to take it counts too. */
static void timed(const char *name)
{
    ObjClassInfo info;
    uint32_t start = TimeEdges();
    int32_t count = obj_class_rescan();
    uint32_t scanned = TimeEdges();
    int32_t result = obj_class_find(name, &info);
    uint32_t found = TimeEdges();

    if (count <= 0 || result) {
        Print("FAIL time %d %d\n", count, result);
        return;
    }
    Print("EDGES %u\n", scanned - start);
    Print("EDGES %u\n", found - scanned);
}

static int32_t number(const char *text)
{
    int32_t value = 0;

    while (*text >= '0' && *text <= '9') {
        value = value * 10 + *text++ - '0';
    }
    return value;
}

static void clear(void)
{
    char *line = listing;
    char path[64];

    if (DirList(CLASS_DIR, (uint8_t *)listing, LIST_BYTES) < 0) {
        Print("FAIL list\n");
        return;
    }
    while (*line) {
        char *end = strchr(line, '\n');

        *end = 0;
        strcpy(path, CLASS_DIR "/");
        strcat(path, line);
        if (FileDelete(path)) {
            Print("FAIL delete %s\n", path);
        }
        line = end + 1;
    }
    if (FileDelete(CLASS_DIR)) {
        Print("FAIL delete folder\n");
    }
    Print("CLEARED\n");
}

int main(int argc, char **argv)
{
    const char *verb = argc > 1 ? argv[1] : "";

    if (!strcmp(verb, "list")) {
        list();
    } else if (!strcmp(verb, "find") && argc > 2) {
        find(argv[2]);
    } else if (!strcmp(verb, "rescan")) {
        Print("RESCAN %d\n", obj_class_rescan());
    } else if (!strcmp(verb, "add") && argc > 3) {
        if (add(argv[2], argv[3], argc > 4 ? argv[4] : 0)) {
            Print("ADDED\n");
        }
    } else if (!strcmp(verb, "fill") && argc > 2) {
        fill(number(argv[2]));
    } else if (!strcmp(verb, "clear")) {
        clear();
    } else if (!strcmp(verb, "block")) {
        Print("%s\n", FileWrite(CLASS_DIR, (uint8_t *)"x", 1) < 0 ? "FAIL block" : "BLOCKED");
    } else if (!strcmp(verb, "time") && argc > 2) {
        timed(argv[2]);
    } else {
        serve(verb, argc > 2 && !strcmp(argv[2], "rescan"));
    }
    Print("END\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
