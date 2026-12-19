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
 * number of argument words each return an error word. None ends the caller.
 *
 * The user exit vector first offers every system call to protected_fast_syscall, on the exit
 * frame itself. A fast service, or any error, is answered there and the frame RESUMEd in place.
 * Every other call is performed by protected_syscall in the restarted task (exit.c). */

/* The service number of a call that pushed none: no export has it. */
#define NO_NUMBER 0xFFFFFFFFu

/* The number on top of frame's count live operands: the call's service number. */
#define NUMBER_OF(frame, count) ((count) != 0 ? (frame)[PFRAME_OPERANDS - 1u + (count)] : NO_NUMBER)

/* The service of number, or NULL, read once from the table. */
#define SERVICE_OF(number) ((number) < PSERVICES ? protected_services[number] : NULL)

/* Makes the continuation in frame return result after the SYSCALL. The arguments are read where
 * RESUME will find the result, which nothing else writes before the next exit. A macro, so the
 * fast path makes no call for it. */
#define FINISH(frame, result)                                                                     \
    (protected_stats.syscalls++, (frame)[PFRAME_COUNT] = 1,                                       \
     (frame)[PFRAME_OPERANDS] = (uint32_t)(result), (frame)[PFRAME_PC] = (frame)[PFRAME_NPC])

/* Answers the system call in frame if it needs no task context: an error, or a fast service.
 * Returns false, with frame unchanged, for a call protected_syscall must perform. This is the
 * fast path: the table is read once and only the service, or the error lookup, is called. */
bool protected_fast_syscall(uint32_t *frame)
{
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t number = NUMBER_OF(frame, count);
    const PService *service = SERVICE_OF(number);
    int32_t result;

    if (frame[PFRAME_REASON] != TRAP_SYSCALL) {
        return false;
    }
    PPROBE_SERVICE(number);
    if (service == NULL || service->args != count - 1u) {
        result = protected_service_error(number);
    } else if (!service->fast) {
        return false;
    } else {
        PPROBE(PPROBE_CALL);
        result = service->call(&frame[PFRAME_OPERANDS]);
        PPROBE(PPROBE_RETURNED);
    }
    FINISH(frame, result);
    return true;
}

/* Performs the system call saved in process's frame as the running task, which may block. */
void protected_syscall(PProcess *process)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t number = NUMBER_OF(frame, count);
    const PService *service = SERVICE_OF(number);
    int32_t result;

    PPROBE_SERVICE(number);
    if (service == NULL || service->args != count - 1u) {
        result = protected_service_error(number);
    } else {
        PPROBE(PPROBE_CALL);
        result = service->call(&frame[PFRAME_OPERANDS]);
        PPROBE(PPROBE_RETURNED);
    }
    FINISH(frame, result);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
