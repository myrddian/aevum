/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

/* A dense scrolling workload, plus all 256 text attributes for checking
 * palette-bank overflow. Installed only in a private copy of the disk. */
int main(void)
{
    int32_t argc;
    TaskArgv(&argc);
    if (argc > 1) {
        ConClear();
        for (int32_t i = 0; i < 256; i++) {
            ConPutAt(1 + i % 16, i / 16, 'A', (uint8_t)i);
        }
        ConGoto(0, 17);
        return 0;
    }
    for (int32_t i = 1; i <= 600; i++) {
        WaitFrame();
        cons32_print("%u 0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWX\n", i);
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
