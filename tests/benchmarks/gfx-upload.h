/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

/* One naturally aligned RAM buffer and the same byte counts for both libraries. */
#define MIB 1048576u
static uint32_t source[MIB / 4u + 1u];
static const uint32_t sizes[] = {4, 64, 1024, 4096, 65536, MIB};

static int32_t upload(uint32_t bytes, uint32_t offset, bool locked);
static int32_t prepare(void);

int32_t main(int argc, char **argv)
{
    bool locked = argc > 1 && argv[1][0] == 'l';
    int32_t result = prepare();
    for (uint32_t i = 0; !result && i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        for (uint32_t offset = 0; !result && offset < 2; offset++) {
            result = upload(sizes[i], offset, locked);
        }
    }
    Print("gb end %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
