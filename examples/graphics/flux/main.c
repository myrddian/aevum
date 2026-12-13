/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "flux.h"

#include <string.h>

/* The shell preserves the spelling of a bare name or relative path. */
static bool tunnel_name(const char *path)
{
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    const char *wanted = "TUNNEL";
    while (*wanted) {
        char c = *name++;
        if (c >= 'a' && c <= 'z') {
            c -= 'a' - 'A';
        }
        if (c != *wanted++) {
            return false;
        }
    }
    return !*name;
}

static bool quit(void)
{
    while (KeyAvail()) {
        int32_t key = GetChar();
        if (key == 3 || key == 'q' || key == 'Q') {
            return true;
        }
    }
    return false;
}

/* Drain frame zero before sampling. The submission interval includes the
 * transform and API calls. Count waits separately through final publication. */
static Cons32DeviceStatus animate(bool bench, uint32_t setup)
{
    uint32_t fence;
    TRY(flux_submit(0, &fence));
    TRY(flux_wait(fence, bench)); /* Interactive V2 can queue frame one immediately. */
    uint32_t blank = *CONS32_VIDEO_FRAME;
    uint32_t start = TimeEdges();
    uint32_t submit = 0;
    for (uint32_t n = 1; bench || !quit(); n++) {
        uint32_t before = TimeEdges();
        TRY(flux_submit(n, &fence));
        submit += TimeEdges() - before;
        bool last = bench && n == FLUX_FRAMES;
        TRY(flux_wait(fence, last));
        if (last) {
            uint32_t elapsed = TimeEdges() - start;
            Print("Flux frames %u blanks %u submit %u device %u elapsed %u\n", n,
                  *CONS32_VIDEO_FRAME - blank, submit / n, flux_cost(), elapsed / n);
            Print("Flux setup %u\n", setup);
            break;
        }
    }
    return CONS32_DEVICE_OK;
}

int main(int argc, char **argv)
{
    /* The V2 executable has two names so both can be boot sessions. */
    bool tunnel = argc > 0 && tunnel_name(argv[0]);
    bool bench = argc > 1 && strcmp(argv[argc - 1], "bench") == 0;
    uint32_t before = TimeEdges();
    Cons32DeviceStatus status = flux_start(tunnel);
    uint32_t setup = TimeEdges() - before;
    if (status == CONS32_DEVICE_OK) {
        status = animate(bench, setup);
        flux_close();
    }
    if (status != CONS32_DEVICE_OK) {
        Print("Flux failed (%d). Check the device and FLUX.DAT.\n", status);
        return 1;
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
