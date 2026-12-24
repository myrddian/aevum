/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// classes [NAME | --rescan]: the object server's classes through LIBOBJ (docs/software/libraries.md).
// Alone it lists them, with NAME it prints that class as a class file, and --rescan has the server
// read /SYS/CLASSES again.
#include <aevum_object.h>
#include "tool.HC"

#define CLASSES_USAGE "classes [NAME | --rescan]"
#define CLASSES_DIR "/SYS/CLASSES"

// The error line of a failed call. Returns 1, the exit code.
static I32 ClassesFail(U8 *verb, const U8 *name, I32 code)
{
    if (code == OBJ_NO_SERVER) {
        "classes: no object server\n";
    } else {
        ToolFail(verb, name, code);
    }
    return 1;
}

static U8 *ClassesServer(U32 server)
{
    switch (server) {
    case OBJ_SERVER_APP:
        return "app";
    case OBJ_SERVER_PROCESS:
        return "process";
    case OBJ_SERVER_PROGRAM:
        return "program";
    case OBJ_SERVER_DESKTOP:
        return "desktop";
    }
    return "-";
}

// The count line, or the error of a count that is a negative code.
static I32 ClassesCount(U8 *verb, I32 count)
{
    if (count < 0) {
        return ClassesFail(verb, CLASSES_DIR, count);
    }
    "%d classes\n", count;
    return 0;
}

static I32 ClassesList(void)
{
    static ObjClassInfo list[OBJ_CLASSES_MAX];
    I32 count = obj_class_list(list, OBJ_CLASSES_MAX);

    for (I32 i = 0; i < count; i++) {
        "%-16s%-8s%s\n", list[i].name, ClassesServer(list[i].server), list[i].code[0] ? list[i].code : "-";
    }
    return ClassesCount("list", count);
}

// KEY=value, or nothing for an absent key.
static U0 ClassesKey(U8 *key, U8 *value)
{
    if (value[0] != 0) {
        "%s=%s\n", key, value;
    }
}

static I32 ClassesShow(const U8 *name)
{
    ObjClassInfo info;
    I32 result = obj_class_find(name, &info);

    if (result == KERR_NOT_FOUND) {
        "classes: no class %s\n", name;
        return 1;
    }
    if (result != 0) {
        return ClassesFail("find", name, result);
    }
    ClassesKey("CLASS", info.name);
    "VERSION=%u\n", info.version;
    ClassesKey("NAME", info.label);
    ClassesKey("ICON", info.icon);
    "SERVER=%s\n", ClassesServer(info.server);
    if (info.run != OBJ_RUN_NONE) {
        "RUN=%s\n", info.run == OBJ_RUN_CONSOLE ? "console" : "window";
    }
    ClassesKey("CODE", info.code);
    ClassesKey("INTERFACES", info.interfaces);
    ClassesKey("FILES", info.files);
    return 0;
}

I32 main(I32 argc, U8 **argv)
{
    U32 flags;
    I32 first;

    if (argc == 2 && strcmp(argv[1], "--rescan") == 0) {
        return ClassesCount("rescan", obj_class_rescan());
    }
    first = ToolOptions(argc, argv, "", &flags);
    if (first < 0 || argc - first > 1) {
        return ToolUsage(CLASSES_USAGE);
    }
    return first == argc ? ClassesList() : ClassesShow(argv[first]);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
