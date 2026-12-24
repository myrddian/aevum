/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

/* ENTRY check PATH: tries what desktop.v1 must refuse of the requests that name an object by its file,
 * then changes PATH's name and icon. ENTRY change PATH NAME ICON changes them. Run in
 * a shell on DESKTOP by tests/integration/gui/props.py. */

#include "../../../system/props/props.h"

static int32_t failures;

static void check(const char *what, int32_t got, int32_t wanted)
{
    if (got != wanted) {
        Print("FAIL %s: %d, not %d\n", what, got, wanted);
        failures++;
    }
}

static int32_t changed(const DesktopEntry *from, const char *name, const char *icon, uint32_t stamp)
{
    DesktopEntry e = *from;

    memset(e.name, 0, sizeof(e.name));
    memset(e.icon, 0, sizeof(e.icon));
    memcpy(e.name, name, strlen(name) < sizeof(e.name) ? strlen(name) : sizeof(e.name));
    memcpy(e.icon, icon, strlen(icon) < sizeof(e.icon) ? strlen(icon) : sizeof(e.icon));
    e.stamp = stamp;
    return props_request(DESKTOP_CHANGE, &e);
}

static void refusals(const DesktopEntry *good)
{
    static const char long_name[] = "12345678901234567890123456789012345678901";
    static DesktopEntry e;
    KMessage msg;

    strcpy(e.path, "/HOME/USER/DESKTOP/NONE.OBJ");
    check("read of no object", props_request(DESKTOP_READ, &e), KERR_NOT_FOUND);
    strcpy(e.path, "/BIN/SHELL");
    check("read outside the desktop", props_request(DESKTOP_READ, &e), KERR_NOT_FOUND);
    memset(e.path, 'A', sizeof(e.path));
    check("read of a path without an end", props_request(DESKTOP_READ, &e), KERR_INVALID);
    msg.type = DESKTOP_READ;
    msg.size = 0;
    check("send", MsgSend(PortFind(DESKTOP_PORT), &msg, &msg), 0);
    check("read without a block", (int32_t)msg.type, KERR_INVALID);

    check("change of another version", changed(good, "New", "logo", good->stamp + 1), KERR_EXISTS);
    check("change to no name", changed(good, "", "logo", good->stamp), KERR_INVALID);
    check("change to a second line", changed(good, "A\nTARGET=/BIN/RM", "logo", good->stamp), KERR_INVALID);
    check("change to 41 characters", changed(good, long_name, "logo", good->stamp), KERR_INVALID);
    check("change to no icon", changed(good, "New", "", good->stamp), KERR_INVALID);
    check("change to an icon of two lines", changed(good, "New", "a\nb", good->stamp), KERR_INVALID);
    e = *good;
    e.stamp++;
    check("open of another version", props_request(DESKTOP_ACTIVATE, &e), KERR_EXISTS);
    e = *good;
    check("read again", props_request(DESKTOP_READ, &e), 0);
    check("nothing was written", memcmp(&e, good, sizeof(e)), 0);
}

static void check_all(const char *path)
{
    static DesktopEntry good, e;

    strcpy(good.path, path);
    check("read", props_request(DESKTOP_READ, &good), 0);
    refusals(&good);
    e = good;
    strcpy(e.name, "1234567890123456789012345678901234567890");
    strcpy(e.icon, "unknown");
    check("change", props_request(DESKTOP_CHANGE, &e), 0);
    check("a new version", e.stamp != good.stamp, 1);
    check("the ID stays", strcmp(e.id, good.id), 0);
    check("the target stays", strcmp(e.target, good.target), 0);
    check("the name is new", (int32_t)strlen(e.name), 40);
    check("the icon is new", strcmp(e.icon, "unknown"), 0);
    Print(failures ? "ENTRY failed\n" : "ENTRY passed\n");
}

int main(int argc, char **argv)
{
    static DesktopEntry e;

    if (argc == 3) {
        check_all(argv[2]);
        return failures != 0;
    }
    if (argc != 5) {
        return 1;
    }
    strcpy(e.path, argv[2]);
    int32_t status = props_request(DESKTOP_READ, &e);
    if (status == 0) {
        strcpy(e.name, argv[3]);
        strcpy(e.icon, argv[4]);
        status = props_request(DESKTOP_CHANGE, &e);
    }
    Print("ENTRY change %d\n", status);
    return status != 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
