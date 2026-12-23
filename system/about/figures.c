/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <string.h>

#include <aevum_compact.h>
#include <kernel.h>

#include "../libgui/protocol.h"
#include "about.h"

/* Where each figure comes from: the kernel's own calls, the graphics feature registers, and for the
 * frame rate and the screen's size the desktop (GUI_STATUS_GET), which alone knows them. */

#define PAGE_KIB 4u
#define SECTORS_PER_KIB 2u
#define SECONDS_A_DAY 86400u

enum { KERNEL = 0, DISPLAY = 1, MEMORY = 2, DISK = 3, FRAME_RATE = 4, UPTIME = 5 };

static const char *const names[ABOUT_FIGURES] = {"Kernel", "Display", "Memory", "Disk", "Frame rate", "Uptime"};

const char *about_figure_name(int32_t i)
{
    return names[i];
}

/* Appends text to out, a figure's ABOUT_TEXT bytes, cut to fit. */
static void add(char *out, const char *text)
{
    int32_t at = (int32_t)strlen(out);

    while (*text && at < ABOUT_TEXT - 1) {
        out[at++] = *text++;
    }
    out[at] = 0;
}

/* Appends n in decimal, with zeros before it up to digits digits. */
static void add_number(char *out, uint32_t n, int32_t digits)
{
    char text[11];
    int32_t at = 10;

    text[10] = 0;
    while (n || digits > 0 || at == 10) {
        text[--at] = (char)('0' + n % 10u);
        n /= 10u;
        digits--;
    }
    add(out, text + at);
}

/* kib as "N.N MiB", rounded down so that free space is never overstated. */
static void add_mebibytes(char *out, uint32_t kib)
{
    add_number(out, kib / 1024u, 1);
    add(out, ".");
    add_number(out, kib % 1024u * 10u / 1024u, 1);
    add(out, " MiB");
}

static void read_memory(char *out)
{
    KMemInfo info;

    if (MemInfo(&info) == 0) {
        add_mebibytes(out, (info.pool_pages_total - info.pool_pages_used) * PAGE_KIB);
        add(out, " free of ");
        add_number(out, *AEVUM_RAM_SIZE >> 20, 1);
        add(out, " MiB");
    }
}

/* DiskFree answers for the volume of the current directory, which the task takes from its parent, and
 * 0 both when that volume is full and when it cannot be read. DirChange fails when the system disk
 * cannot be read, so a 0 after it is a full disk. */
static void read_disk(char *out)
{
    if (DirChange("/") == 0) {
        add_mebibytes(out, DiskFree() / SECTORS_PER_KIB);
        add(out, " free");
    }
}

/* TimeMs starts at boot and wraps after 49 days. */
static void read_uptime(char *out)
{
    uint32_t seconds = TimeMs() / 1000u;

    if (seconds >= SECONDS_A_DAY) {
        add_number(out, seconds / SECONDS_A_DAY, 1);
        add(out, "d ");
    }
    add_number(out, seconds / 3600u % 24u, 2);
    add(out, ":");
    add_number(out, seconds / 60u % 60u, 2);
    add(out, ":");
    add_number(out, seconds % 60u, 2);
}

static bool desktop_status(GuiStatus *out, bool wait)
{
    KMessage msg;
    int32_t service = PortFind(GUI_SERVICE);

    memset(&msg, 0, sizeof msg);
    msg.type = GUI_STATUS_GET;
    if (service < 0) {
        return false;
    }
    int32_t result = wait ? gui_ask(service, &msg) : MsgSend(service, &msg, &msg);
    if (result != 0 || msg.type != 0 || msg.size < sizeof *out) {
        return false;
    }
    memcpy(out, msg.data, sizeof *out);
    return true;
}

/* The device is named only where the registers say it is Graphics V2's compact profile. */
static void read_desktop(char *display, char *rate, bool wait)
{
    GuiStatus status;

    if (!desktop_status(&status, wait)) {
        return;
    }
    bool v2 = (*AEVUM_IRQ_ENABLE & (1u << 8)) && AEVUM_COMPACT_PROFILE(*AEVUM_SYSTEM_FEATURES);
    add(display, v2 ? "Graphics V2, " : "");
    add_number(display, status.width, 1);
    add(display, " x ");
    add_number(display, status.height, 1);
    add_number(rate, status.frame_rate, 1);
    add(rate, " per second");
}

void about_figures_read(AboutFigures *out, bool wait)
{
    memset(out, 0, sizeof *out);
    add(out->text[KERNEL], KernelRelease());
    read_desktop(out->text[DISPLAY], out->text[FRAME_RATE], wait);
    read_memory(out->text[MEMORY]);
    read_disk(out->text[DISK]);
    read_uptime(out->text[UPTIME]);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
