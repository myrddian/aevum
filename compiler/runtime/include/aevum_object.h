/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_OBJECT_H
#define AEVUM_OBJECT_H

#include <stdint.h>

/* LIBOBJ v1: the class registry, which the object server, /BIN/OBJSERV, reads from /SYS/CLASSES
 * (spec/abi/objects-v1.md). C and HolyC32 both include this header. */
#define OBJ_CLASSES_MAX 64
#define OBJ_CLASS_FILE_MAX 512
#define OBJ_NO_SERVER (-100) /* no object server answered; no kernel call returns this */

/* SERVER: where the class's code runs. */
enum { OBJ_SERVER_APP = 1, OBJ_SERVER_PROCESS = 2, OBJ_SERVER_PROGRAM = 3, OBJ_SERVER_DESKTOP = 4 };
/* RUN: how a SERVER=program class starts. Every other server has OBJ_RUN_NONE. */
enum { OBJ_RUN_NONE = 0, OBJ_RUN_WINDOW = 1, OBJ_RUN_CONSOLE = 2 };

/* One class, as its file, /SYS/CLASSES/NAME.CLS, describes it. Every string ends in a NUL, and an
 * absent key leaves it empty. */
typedef struct ObjClassInfo {
    char name[16];
    uint32_t version;
    uint32_t server;
    uint32_t run;
    char label[32];
    char icon[16];
    char code[96];
    char interfaces[64]; /* as written: names with commas between */
    char files[32];      /* suffixes in upper case with commas between */
} ObjClassInfo;

/* Each call waits up to 2 seconds for a server that is missing or busy, then returns OBJ_NO_SERVER
 * or KERR_BUSY. After one OBJ_NO_SERVER the program's later calls do not wait for a missing one. */

/* The number of classes, in name order of their files. KERR_NO_SPACE when capacity is less or
 * there is no room to map the list, and the count alone for a null out. */
int32_t obj_class_list(ObjClassInfo *out, int32_t capacity);
int32_t obj_class_find(const char *name, ObjClassInfo *out); /* 0, KERR_NOT_FOUND or OBJ_NO_SERVER */
int32_t obj_class_rescan(void);                              /* the new count, or KERR_IO when the scan ended early */

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
