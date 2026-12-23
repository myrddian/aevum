/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_OBJECT_PROTOCOL_H
#define AEVUM_OBJECT_PROTOCOL_H

#include <aevum_object.h>
#include <kernel.h>
#include <string.h>

/* The object server's requests (spec/abi/objects-v1.md). A reply is one signed status in type. */
#define OBJ_SERVICE "objects.v1"
#define OBJ_CLASS_LIST 1u   /* KSharedRange of OBJ_CLASSES_MAX records. The reply's type is the count */
#define OBJ_CLASS_FIND 2u   /* ObjClassFind. Fills one record. 0 or KERR_NOT_FOUND */
#define OBJ_CLASS_RESCAN 3u /* Empty. A call is answered with the new count. A post is not answered */
#define OBJ_CLASS_WATCH 4u  /* A post only: ObjClassWatch */

/* Posted to a watcher's port. */
#define OBJ_EVENT_TABLE 101u   /* int32_t handle: the range of a watch request is filled */
#define OBJ_EVENT_CHANGED 102u /* Empty: a rescan is complete. Post a new watch request to read it */

typedef struct ObjClassFind {
    KSharedRange out; /* exactly one ObjClassInfo */
    char name[16];
} ObjClassFind;

typedef struct ObjClassWatch {
    KSharedRange out; /* exactly one ObjClassTable */
    int32_t port;     /* where events go, from now until the port closes */
} ObjClassWatch;

typedef struct ObjClassTable {
    uint32_t generation; /* 1 after the first scan, one more after each rescan */
    uint32_t count;
    char problem[64];    /* the scan's first problem, or empty */
    ObjClassInfo classes[OBJ_CLASSES_MAX];
} ObjClassTable;

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
