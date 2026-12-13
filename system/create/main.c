/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "cart.h"
#include "runtime.h"
#include <stdint.h>
#include <string.h>

static bool step(void)
{
    update();
    return true;
}

int main(int argc, char **argv)
{
    char path[256];
    const char *slash = argc ? strrchr(argv[0], '/') : NULL;
    uint32_t n = slash ? slash + 1 - argv[0] : 0;
    if (n + sizeof "WORLD.DAT" > sizeof path) {
        return 1;
    }
    memcpy(path, argv[0], n);
    strcpy(path + n, "WORLD.DAT");
    return cart_run(path, step);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
