/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected/protected.h"

void KernelMain(void)
{
    if (protected_init() != 0) {
        Panic("cannot initialize protected launch");
    }
    program_prepare = &protected_prepare;
    kernel_run_session();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
