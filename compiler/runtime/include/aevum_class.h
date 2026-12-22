/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_CLASS_H
#define AEVUM_CLASS_H

#include <stdint.h>

/* The GUI's class registry: what one /SYS/CLASSES/NAME.CLS file says about a class. C and HolyC32
 * both include this header. */
#define GUI_CLASSES_MAX 64
#define GUI_CLASS_FILE_MAX 512

/* SERVER: where the class's code runs. */
enum { GUI_SERVER_APP = 1, GUI_SERVER_PROCESS = 2, GUI_SERVER_PROGRAM = 3, GUI_SERVER_DESKTOP = 4 };
/* RUN: how a SERVER=program class starts. Every other server has GUI_RUN_NONE. */
enum { GUI_RUN_NONE = 0, GUI_RUN_WINDOW = 1, GUI_RUN_CONSOLE = 2 };

/* One class. Every string ends in a NUL, and an absent key leaves it empty. */
typedef struct GuiClassInfo {
    char name[16];
    uint32_t version;
    uint32_t server;
    uint32_t run;
    char label[32];
    char icon[16];
    char code[96];
    char interfaces[64]; /* as written: names with commas between */
    char files[32];      /* suffixes in upper case with commas between */
} GuiClassInfo;

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
