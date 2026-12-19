/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* The system call dispatcher (spec/abi/kernel-v16.md#system-calls). SYSCALL leaves user mode
 * with the live operands saved in the frame: the service number on top and, below it, the
 * arguments the caller passed, oldest first, since a v7 callee starts with only its arguments live
 * and the stub pushes the number. Service n is kernel export n. The dispatcher consumes every
 * live word and leaves exactly one, the result, then the continuation resumes at NPC. A service
 * number that is no export, an export protected programs may not call and a call with the wrong
 * number of argument words each return an error word. None ends the caller. */

/* The result of service number with argc argument words at args. */
static int32_t dispatch(uint32_t number, const uint32_t *args, uint32_t argc)
{
    const PService *service;

    if (number >= kernel_export_count) {
        protected_stats.unknown++;
        return KERR_NO_SERVICE;
    }
    service = protected_service(number);
    if (service == NULL) {
        protected_stats.refused++;
        return KERR_REFUSED;
    }
    if (argc != service->args) {
        return KERR_INVALID;
    }
    return service->call(args);
}

/* Performs the system call saved in process's frame and makes its continuation return the result
 * after the SYSCALL. The arguments are read where RESUME will find the result, which nothing
 * else writes before the next exit. */
void protected_syscall(PProcess *process)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    int32_t result = KERR_NO_SERVICE;

    if (count != 0) {
        result = dispatch(frame[PFRAME_OPERANDS + count - 1u], &frame[PFRAME_OPERANDS], count - 1u);
    } else {
        protected_stats.unknown++;
    }
    frame[PFRAME_COUNT] = 1;
    frame[PFRAME_OPERANDS] = (uint32_t)result;
    frame[PFRAME_PC] = frame[PFRAME_NPC];
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
