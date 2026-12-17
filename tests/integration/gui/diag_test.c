/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// CREATE's diagnostic parser, DiagParse, on the host: both forms, and the limits of each.
#include <stdio.h>
#include <string.h>

typedef unsigned char U8;
typedef int I32;
typedef int Bool;
#define true 1
#define false 0

#include "../../../system/create/diag.HC"

static int failures;

static void check(const char *line, Bool ok, const char *file, I32 number)
{
    U8 got_file[25] = "";
    I32 got = -1;
    Bool result = DiagParse((const U8 *)line, got_file, &got);

    if (result != ok || (ok && (strcmp((const char *)got_file, file) || got != number))) {
        printf("FAIL \"%s\": %d \"%s\" %d\n", line, result, got_file, got);
        failures++;
    } else if (!ok && got != -1) {
        printf("FAIL \"%s\": number written on failure\n", line);
        failures++;
    }
}

int main(void)
{
    check("GAME.C(16)", 1, "GAME.C", 16);
    check("GAME.C:16:", 1, "GAME.C", 16);
    check("GAME.C:16: error: x", 1, "GAME.C", 16);
    check("GAME.C(16) error", 1, "GAME.C", 16);
    check("GAME.C(16", 0, "", 0);
    check("GAME.C:16", 0, "", 0);
    check("GAME.C()", 0, "", 0);
    check("GAME.C::", 0, "", 0);
    check("GAME.C(0)", 0, "", 0);
    check("GAME.C:0:", 0, "", 0);
    check("GAME.C(16:", 0, "", 0);
    check("GAME.C:16)", 0, "", 0);
    check("GAME.C(1x)", 0, "", 0);
    check("GAME.C 16:", 0, "", 0);
    check("LIBC.O: undefined symbol", 0, "", 0);
    check("GAME.LSP read: reader-error", 0, "", 0);
    check("", 0, "", 0);
    check(":16:", 0, "", 0);
    check("(16)", 0, "", 0);
    check("ABCDEFGHIJKLMNOPQRSTUVWX:5:", 1, "ABCDEFGHIJKLMNOPQRSTUVWX", 5);
    check("ABCDEFGHIJKLMNOPQRSTUVWXY:5:", 0, "", 0);
    check("ABCDEFGHIJKLMNOPQRSTUVWXY(5)", 0, "", 0);
    check("GAME.C:999999:", 1, "GAME.C", 999999);
    check("GAME.C:1000000:", 0, "", 0);
    check("GAME.C(1000000)", 0, "", 0);
    if (!failures) {
        printf("DiagParse: both forms and their limits passed\n");
    }
    return failures != 0;
}
