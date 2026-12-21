/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>

/* Read the first word past installed RAM to trigger a bus error (reason 12). The MCP debug
 * test (tests/integration/kernel/debug.sh) then inspects the crash and runs PATCHME. */

int main(void)
{
    return *(volatile int *)*CONS32_RAM_SIZE;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
