/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_KERNEL_PROTECTED_PROBE_H
#define CONS32_KERNEL_PROTECTED_PROBE_H

#include <stdint.h>

/* Stage probes for the cost of a system call through the kernel. Set PPROBE_ENABLED to 1 to build
 * them: each PPROBE(stage) then reads the clock edge counter (RDCTX 15) into pprobe_edges, and
 * pprobe_finish keeps the stages of the cheapest call of service pprobe_service seen so far.
 * Built as 0, every probe is nothing and pprobe_best stays zero. */
#define PPROBE_ENABLED 0

enum {
    PPROBE_EXIT,     /* first statement of the user exit vector */
    PPROBE_VECTOR,   /* the slow path reinstalled the kernel trap vector */
    PPROBE_SERVE,    /* the restarted task reached its service of the exit */
    PPROBE_CALL,     /* the service found, about to be called */
    PPROBE_RETURNED, /* the service returned */
    PPROBE_ENTER,    /* entry back to user mode began */
    PPROBE_RESUME,   /* just before RESUME */
    PPROBE_STAGES
};

extern uint32_t pprobe_edges[PPROBE_STAGES];
extern uint32_t pprobe_best[PPROBE_STAGES]; /* edges from PPROBE_EXIT, 0 where not reached */
extern uint32_t pprobe_service;             /* the service whose cheapest call is kept */
extern uint32_t pprobe_current;             /* the service of the exit being served */

#if PPROBE_ENABLED
#define PPROBE(stage) (pprobe_edges[stage] = __builtin_rdctx(15))
#define PPROBE_SERVICE(number) (pprobe_current = (number))
void pprobe_finish(void);
#else
#define PPROBE(stage) do { } while (0)
#define PPROBE_SERVICE(number) do { } while (0)
#define pprobe_finish() do { } while (0)
#endif

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
