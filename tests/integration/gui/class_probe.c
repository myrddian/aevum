/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "protocol.h"

/* The class registry probe (tests/integration/gui/classes.py, tests/gui/class_bench.py): a console
 * program with no window, which takes one verb and prints what came of it, then END.
 *   list           CLASS name server run files for each class, then COUNT and the number
 *   find NAME      FOUND name code, or FIND and the error
 *   rescan         RESCAN and the new number
 *   add NAME FILE  writes a valid program class called NAME to /SYS/CLASSES/FILE: ADDED. A third
 *                  word is its FILES
 *   fill N         writes N classes z00, z01 and so on: FILLED
 *   clear          deletes every file in the folder, then the folder: CLEARED
 *   block          writes a file in the missing folder's place: BLOCKED
 *   time NAME      EDGES n for one rescan, then EDGES n for one find of NAME
 *   refuse         PASS and a name for each malformed request the desktop answers KERR_INVALID */

#define CLASS_DIR "/SYS/CLASSES"
#define LIST_BYTES 8192

static GuiClassInfo classes[GUI_CLASSES_MAX];
static char listing[LIST_BYTES];

static void list(void)
{
    int32_t count = gui_class_list(0, 0);

    if (count > 0 && gui_class_list(classes, count - 1) != KERR_NO_SPACE) {
        Print("FAIL capacity\n");
    }
    count = gui_class_list(classes, GUI_CLASSES_MAX);
    for (int32_t i = 0; i < count; i++) {
        Print("CLASS %s %u %u %s\n", classes[i].name, classes[i].server, classes[i].run, classes[i].files);
    }
    Print("COUNT %d\n", count);
}

static void find(const char *name)
{
    GuiClassInfo info;
    int32_t result = gui_class_find(name, &info);

    if (result) {
        Print("FIND %d\n", result);
    } else {
        Print("FOUND %s %s\n", info.name, info.code);
    }
}

static bool add(const char *name, const char *file, const char *suffixes)
{
    char path[64];
    char text[GUI_CLASS_FILE_MAX];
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

/* Each call is timed as its caller sees it, so the wait for the desktop to take it counts too. */
static void timed(const char *name)
{
    GuiClassInfo info;
    uint32_t start = TimeEdges();
    int32_t count = gui_class_rescan();
    uint32_t scanned = TimeEdges();
    int32_t result = gui_class_find(name, &info);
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

/* Sends type with size bytes of data straight to the desktop: the reply's type, or the send error. */
static int32_t send(uint32_t type, const void *data, uint32_t size)
{
    int32_t service = PortFind(GUI_SERVICE);
    KMessage msg = {0};
    int32_t result;

    msg.type = type;
    msg.size = size;
    memcpy(msg.data, data, size);
    result = service < 0 ? service : MsgSend(service, &msg, &msg);
    return result ? result : (int32_t)msg.type;
}

static void refused(const char *name, int32_t result)
{
    Print("%s %s %d\n", result == KERR_INVALID ? "PASS" : "FAIL", name, result);
}

static void refuse(void)
{
    uint32_t bytes = GUI_CLASSES_MAX * sizeof(GuiClassInfo);
    KSharedRange range = {0, 0, 0};
    GuiClassFind wanted = {0};

    range.handle = ShmCreate(bytes);
    if (range.handle <= 0) {
        Print("FAIL create\n");
        return;
    }
    /* The retired request, as it was once well formed: 32 records of 24 bytes. */
    range.size = 32 * 24;
    refused("retired_16", send(16, &range, sizeof range));
    range.size = bytes - sizeof(GuiClassInfo);
    refused("list_size", send(GUI_CLASS_LIST, &range, sizeof range));
    wanted.out = range;
    wanted.out.size = sizeof(GuiClassInfo);
    memset(wanted.name, 'a', sizeof wanted.name);
    refused("find_unterminated", send(GUI_CLASS_FIND, &wanted, sizeof wanted));
    refused("rescan_payload", send(GUI_CLASS_RESCAN, &range, sizeof range));
    ShmClose(range.handle);
}

int main(int argc, char **argv)
{
    const char *verb = argc > 1 ? argv[1] : "";

    if (!strcmp(verb, "list")) {
        list();
    } else if (!strcmp(verb, "find") && argc > 2) {
        find(argv[2]);
    } else if (!strcmp(verb, "rescan")) {
        Print("RESCAN %d\n", gui_class_rescan());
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
    } else if (!strcmp(verb, "refuse")) {
        refuse();
    }
    Print("END\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
