/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../../../kernel/kernel.h"

/* Physical bus diagnostics require supervisor mode. Only the named
 * test targets boot this image. It never ships on the system disk. */
void KernelMain(void)
{
    kernel_run_session();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
