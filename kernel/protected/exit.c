/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* User entry and the user exit (spec/abi/kernel-v16.md#entry-and-exits, ADR 0069).
 *
 * A protected task enters user mode only through protected_enter, which installs the user exit
 * vector, writes ROOT if another address space was loaded and RESUMEs the task's saved
 * continuation. Every exit from user mode, SYSCALL, an interrupt or a fault, is delivered to
 * ProtectedExit on the exit frame's stacks with interrupts off. It copies the frame into the
 * process, frees the frame, reinstalls the kernel's own trap vector (trap.c) and restarts the
 * task on its own stack slot in protected_serve, with interrupts on and no lock level, as a trap
 * recovery restarts a task. So a service runs as its task: it may block, be preempted and take
 * an ordinary kernel trap. An interrupt still pending at the exit is served there, as soon as the
 * restarted context enables interrupts, by the ordinary interrupt handler, which may switch
 * tasks. The continuation then resumes at PC, or after a system call at NPC with the result in
 * its operands. A fault the kernel cannot repair ends the task; the first release repairs none. */

#define EXIT_DATA_WORDS 256u
#define EXIT_RETURN_WORDS 256u

PStats protected_stats;

static uint32_t exit_frame[PFRAME_WORDS];
static uint32_t exit_data_stack[EXIT_DATA_WORDS];
static uint32_t exit_return_stack[EXIT_RETURN_WORDS];
static PProcess *processes[TASK_CAPACITY]; /* a task's process, or a stale or NULL pointer */
static uint32_t loaded_root;               /* the ROOT last written, 0 after any table edit */
static bool user_active;                   /* set from just before RESUME to the next exit */

/* Fills the exit frame's trap stacks. */
void protected_exit_init(void)
{
    uint32_t ds_base = (uint32_t)&exit_data_stack[EXIT_DATA_WORDS];
    uint32_t rs_base = (uint32_t)&exit_return_stack[EXIT_RETURN_WORDS];

    exit_frame[PFRAME_STATUS] = 0;
    exit_frame[PFRAME_TRAP_DS_LIMIT] = (uint32_t)exit_data_stack;
    exit_frame[PFRAME_TRAP_DS_BASE] = ds_base;
    exit_frame[PFRAME_TRAP_DSP] = ds_base;
    exit_frame[PFRAME_TRAP_RS_LIMIT] = (uint32_t)exit_return_stack;
    exit_frame[PFRAME_TRAP_RS_BASE] = rs_base;
    exit_frame[PFRAME_TRAP_RSP] = rs_base;
}

/* Makes process the running task's. The entry of an ended task is never read: only a task
 * that attached a process enters user mode, and it reads its own entry. */
void protected_attach(PProcess *process)
{
    process->task = sched_current();
    processes[process->task->entry->id] = process;
}

/* The running task's process, or NULL for a task that is not protected. */
PProcess *protected_current(void)
{
    Task *task = sched_current();
    PProcess *process = processes[task->entry->id];

    return process != NULL && process->task == task ? process : NULL;
}

/* After any edit of any process's tables: the next entry writes ROOT, which empties both TLBs,
 * even when the root frame is the one loaded, since it may now hold another process's tables. */
void protected_tables_changed(void)
{
    loaded_root = 0;
}

/* Enters process's saved continuation in user mode. It never returns. The kernel lock level it
 * takes stays until the next exit, where sched_restart drops it: no kernel code runs meanwhile. */
void protected_enter(PProcess *process)
{
    kernel_lock();
    exit_frame[PFRAME_STATUS] = 0;
    __builtin_settvec(exit_frame, &ProtectedExit);
    if (loaded_root != process->root) {
        __builtin_wrctx_mmu(MMU_ROOT, process->root);
        loaded_root = process->root;
    }
    user_active = true;
    __builtin_wrctx_mmu(MMU_RESUME, (uint32_t)process->frame);
    Panic("protected_enter: RESUME returned");
}

/* Ends the running task for an exit the kernel does not repair, with a TRAP line as trap.c
 * prints for a kernel task, and exit code -1 as a trapped task's. */
static void terminate(const PProcess *process)
{
    const Task *self = sched_current();
    const uint32_t *frame = process->frame;

    protected_stats.terminated++;
    Print("TRAP task %u %s: user status %02x reason %u at %08x address %08x\n", self->entry->id,
          self->entry->name, process->status, frame[PFRAME_REASON], frame[PFRAME_PC],
          frame[PFRAME_FAULT_ADDRESS]);
    TaskExit(-1);
}

/* The restarted task's service of its last exit, on its own stack slot. */
static void protected_serve(void)
{
    PProcess *process = protected_current();
    uint32_t kind = process->status & MMU_STATUS_KIND;

    if (kind == MMU_KIND_TRAP && process->frame[PFRAME_REASON] == TRAP_SYSCALL) {
        protected_stats.syscalls++;
        protected_syscall(process);
    } else if (kind == MMU_KIND_IRQ) {
        protected_stats.interrupts++; /* served when this context enabled interrupts */
    } else {
        terminate(process);
    }
    protected_enter(process);
}

/* The user exit vector, entered by trap delivery on the exit frame's stacks with interrupts off.
 * Only words up to the live operands are copied. A supervisor trap cannot arrive here unless the
 * kernel faults between installing this vector and RESUME, which is a kernel bug. */
void ProtectedExit(void)
{
    uint32_t status = __builtin_rdctx_mmu(MMU_STATUS);
    PProcess *process = protected_current();
    uint32_t count = exit_frame[PFRAME_COUNT];

    if (!user_active || (status & MMU_STATUS_USER) == 0 || process == NULL || count > 64u) {
        Panic("ProtectedExit: a trap outside user mode");
    }
    user_active = false;
    memcpy(process->frame, exit_frame, (PFRAME_OPERANDS + count) * 4u);
    process->status = status;
    exit_frame[PFRAME_STATUS] = 0;
    trap_init();
    sched_restart(process->task, &protected_serve);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
