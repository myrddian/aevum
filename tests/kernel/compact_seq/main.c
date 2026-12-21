/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../../../kernel/kernel.h"
#include "../../../kernel/seq_abi.h"
#include "../../../kernel/machine_profile.h"

/* Kernel sequencer jobs on the compact DMA banks (ADR 0075), run on the compact machine. A task
 * holding the graphics claim prepares a job whose COPY moves a pattern from its DATA into the
 * frame slot window, starts it and waits for DONE, then compares the window. It then prepares
 * lists the admission must refuse: a MOVE to the interrupt controller, a COPY to the disk window
 * and a COPY that runs past the slot window. It fails at once (2) unless the kernel found the compact
 * machine. KernelMain halts with TOS 1 when all pass, else 0. */

#define WORDS 64u
#define SLOTS 0xF0260000u
#define TARGET (SLOTS + 0x100u)
#define PASSED 0x600D

static volatile int32_t outcome;
static uint32_t source[WORDS];

static const uint32_t copy_list[] = { 0x30000000u, 0u, 0x50000003u, 0u, 0u, 0u };
static const uint32_t irq_list[] = { 0x1005A004u, 0u, 0u, 0u };

static int32_t prepare(const uint32_t *list, uint32_t pairs, const uint32_t *desc)
{
    SeqConfig config = { list, pairs, desc, desc != NULL ? 1u : 0u, WORDS * 4u, SEQ_AUTH_GRAPHICS, 0u, 0u };

    return SeqPrepareGraphics(&config, source);
}

/* Whether a job of list and desc is refused, at preparation or at its start. */
static bool refused(const uint32_t *list, uint32_t pairs, const uint32_t *desc)
{
    int32_t handle = prepare(list, pairs, desc);
    int32_t started;

    if (handle < 0) {
        return true;
    }
    started = SeqStartGraphics((uint32_t)handle);
    SeqClose((uint32_t)handle);
    return started != 0;
}

static int32_t check_copy(void)
{
    static const uint32_t desc[4] = { 0u, TARGET, WORDS, 0u };
    const volatile uint32_t *window = (const volatile uint32_t *)TARGET;
    SeqStatusInfo status;
    int32_t handle;
    uint32_t i;

    for (i = 0; i < WORDS; i++) {
        source[i] = 0x5EC00000u + i * 0x01010101u;
    }
    handle = prepare(copy_list, 3u, desc);
    if (handle < 0) {
        return 10;
    }
    if (SeqStartGraphics((uint32_t)handle) != 0) {
        return 11;
    }
    if (SeqWait((uint32_t)handle, SEQ_EVENT_DONE, 100u, &status) != 0 || status.state != 9u) {
        return 12;
    }
    for (i = 0; i < WORDS; i++) {
        if (window[i] != source[i]) {
            return 13;
        }
    }
    return SeqClose((uint32_t)handle) == 0 ? 0 : 14;
}

static int32_t check_refusals(void)
{
    static const uint32_t disk[4] = { 0u, 0xF0054000u, WORDS, 0u };
    static const uint32_t past[4] = { 0u, SLOTS + 0x4000u - 8u, WORDS, 0u };

    if (!refused(irq_list, 2u, NULL)) {
        return 20;
    }
    if (!refused(copy_list, 3u, disk)) {
        return 21;
    }
    if (GraphicsLocks(1, NULL) != KERR_REFUSED || GraphicsLocks(0, NULL) != 0) {
        return 23;
    }
    return refused(copy_list, 3u, past) ? 0 : 22;
}

static void run(void)
{
    int32_t result = !machine_compact ? 2 : GraphicsAcquire() == 0 ? check_copy() : 1;

    if (result == 0) {
        result = check_refusals();
    }
    outcome = result == 0 ? PASSED : result;
    TaskExit(0);
}

void KernelMain(void)
{
    int32_t id = TaskSpawnFn(&run, "CSEQ", TASK_INTERACTIVE, 0u);

    if (id > 0) {
        TaskWait(id);
    }
    Print("compact seq test: %s (%d)\n", outcome == PASSED ? "PASS" : "FAIL", outcome);
    kernel_halt(outcome == PASSED ? 1u : 0u);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
