/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

/* The stage probes of probe.h. Every stage stamp is cleared after a call, so a stage a path skips
 * reads as 0 in pprobe_best. */

uint32_t pprobe_edges[PPROBE_STAGES];
uint32_t pprobe_best[PPROBE_STAGES];
uint32_t pprobe_service = 0xFFFFFFFFu;
uint32_t pprobe_current = 0xFFFFFFFFu;

#if PPROBE_ENABLED
/* At PPROBE_RESUME: keeps this call's stages if it is the cheapest call of pprobe_service that
 * reached the service, so an error answer to a call of that number is not kept. */
void pprobe_finish(void)
{
    uint32_t total = pprobe_edges[PPROBE_RESUME] - pprobe_edges[PPROBE_EXIT];
    uint32_t i;

    if (pprobe_current == pprobe_service && pprobe_edges[PPROBE_RETURNED] != 0 &&
        (pprobe_best[PPROBE_RESUME] == 0 || total < pprobe_best[PPROBE_RESUME])) {
        for (i = 0; i < PPROBE_STAGES; i++) {
            pprobe_best[i] = pprobe_edges[i] == 0 ? 0 : pprobe_edges[i] - pprobe_edges[PPROBE_EXIT];
        }
    }
    for (i = 0; i < PPROBE_STAGES; i++) {
        pprobe_edges[i] = 0;
    }
    pprobe_current = 0xFFFFFFFFu;
}
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
