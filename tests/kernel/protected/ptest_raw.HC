/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

/* A raw SYSCALL, written as the stubs are but outside them: the service number 7FFF is no export,
 * so the kernel replaces it with KERR_NO_SERVICE. The block leaves the stack as it found it. */

U32 raw_result;

U32 RawUnknown()
{
    asm {
        LIT 0x7FFF
        SYSCALL
        LIT &raw_result
        STORE
    }
    return raw_result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
