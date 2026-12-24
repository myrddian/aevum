/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* User entry and the user exit (spec/abi/kernel-v16.md#entry-and-exits, ADR 0069).
 *
 * A protected task enters user mode only through protected_enter, which makes the process's own
 * frame the trap frame with the user exit vector, writes ROOT if another address space was loaded
 * and RESUMEs that frame. So every exit from user mode, SYSCALL, an interrupt or a fault, is
 * delivered straight into the process's frame and to ProtectedExit, on the shared exit stacks with
 * interrupts off: only one exit is served there at a time. A system call that needs no task
 * context, a fast service or an error, is answered there and the frame RESUMEd in place, which is
 * the fast path. For any other exit ProtectedExit reinstalls the kernel's own trap vector
 * (trap.c) and restarts the task on its own stack slot in protected_serve, with interrupts on and
 * no lock level, as a trap recovery restarts a task. So a service runs as its task: it may block,
 * be preempted and take an ordinary kernel trap. An interrupt still pending at the exit is served
 * there, as soon as the restarted context enables interrupts, by the ordinary interrupt handler,
 * which may switch tasks. The continuation then resumes at PC, or after a system call at NPC with
 * the result in its operands. A fault on a stack page is repaired and the instruction retried at
 * PC (repair.c); any other fault ends the task. */

#define EXIT_DATA_WORDS 256u
#define EXIT_RETURN_WORDS 256u

PStats protected_stats;

static uint32_t exit_data_stack[EXIT_DATA_WORDS];
static uint32_t exit_return_stack[EXIT_RETURN_WORDS];
static PProcess *processes[TASK_CAPACITY]; /* a task's process, or NULL */
static uint32_t loaded_root;               /* the ROOT last written, 0 after any table edit */
static PProcess *user_process;             /* whose frame is the trap frame, until its next exit */

static void device_bus_error(void);

/* Points frame's trap stacks at the exit stacks, once for each process. */
void protected_frame_init(uint32_t *frame)
{
    uint32_t ds_base = (uint32_t)&exit_data_stack[EXIT_DATA_WORDS];
    uint32_t rs_base = (uint32_t)&exit_return_stack[EXIT_RETURN_WORDS];

    frame[PFRAME_TRAP_DS_LIMIT] = (uint32_t)exit_data_stack;
    frame[PFRAME_TRAP_DS_BASE] = ds_base;
    frame[PFRAME_TRAP_DSP] = ds_base;
    frame[PFRAME_TRAP_RS_LIMIT] = (uint32_t)exit_return_stack;
    frame[PFRAME_TRAP_RS_BASE] = rs_base;
    frame[PFRAME_TRAP_RSP] = rs_base;
}

/* Called under the kernel lock, before any of the control pages go away. */
static void detach_process(Task *task)
{
    PProcess *process = processes[task->entry->id];

    if (process) {
        processes[task->entry->id] = NULL;
        protected_depart(process);
    } else {
        protected_cancel(task->entry->id);
    }
}

static void unmap_console(uint32_t id)
{
    for (uint32_t i = 0; i < TASK_CAPACITY; i++) {
        if (processes[i]) {
            if (!vcon_retains_surface(i)) {
                protected_unmap(processes[i], SURFACE_VA(id), 0x100000u);
            }
            protected_unmap(processes[i], HISTORY_VA(id), 0x10000u);
        }
    }
}

void protected_attach(PProcess *process)
{
    process_release = &detach_process;
    trap_bus_error = &device_bus_error;
    console_unmap = &unmap_console;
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

/* Called under the kernel lock or directly on the exit vector with interrupts
 * disabled. Never copy a supervisor entry address into a user mapping. */
int32_t protected_task_info(int32_t id, KTaskInfo *info)
{
    if ((uint32_t)id >= TASK_CAPACITY) {
        return KERR_INVALID;
    }
    if (kernel_task_table[id].state == TASK_FREE) {
        return KERR_NOT_FOUND;
    }
    KTaskInfo snapshot = kernel_task_table[id];
    PProcess *process = processes[id];
    snapshot.entry = 0;
    if (process && process->space) {
        process = process->space;
        snapshot.heap_pages = 0;
        for (uint32_t i = 0; i < process->count; i++) {
            PRun *run = &process->runs[i];
            snapshot.heap_pages += (run->end - run->base) / PAGE_SIZE;
        }
    }
    __builtin_movew((uint32_t *)info, (uint32_t *)&snapshot, sizeof snapshot / 4);
    return 0;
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
    PPROBE(PPROBE_ENTER);
    kernel_lock();
    process->frame[PFRAME_STATUS] = 0;
    /* PAIRSET consumes a physical descriptor containing user virtual bounds. */
    __builtin_pairset(process->pairs);
    __builtin_settvec(process->frame, &ProtectedExit);
    if (loaded_root != process->root) {
        __builtin_wrctx_mmu(MMU_ROOT, process->root);
        loaded_root = process->root;
    }
    user_process = process;
    PPROBE(PPROBE_RESUME);
    pprobe_finish();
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

    PPROBE(PPROBE_SERVE);
    if (process->rejected) {
        terminate(process);
    }
    if (kind == MMU_KIND_TRAP && process->frame[PFRAME_REASON] == TRAP_SYSCALL) {
        protected_syscall(process);
    } else if (kind == MMU_KIND_IRQ) {
        protected_stats.interrupts++; /* served when this context enabled interrupts */
        /* sched_restart drops the user lock directly. Give a partially
         * drained input FIFO the same fresh IRQ span as kernel_unlock.
         * A user loop might never read input or take another slow call. */
        if (input_paused) {
            input_resume_open();
        }
    } else if (!protected_device(process) && !protected_instruction(process) && !protected_repair(process) &&
               !protected_seal(process) && !protected_recover(process)) {
        terminate(process);
    }
    protected_enter(process);
}

/* A bus error in the kernel (KernelTrap). If a driver was making a device access for the running
 * program, the address names no register, and the program ends as for any access a driver refuses.
 * That is so on the exit stacks, where user_process is still set, and in protected_device, which
 * marks the process as driving. Otherwise returns: the trap is the kernel's own. */
static void device_bus_error(void)
{
    PProcess *process = protected_current();

    if (process == NULL || (!process->driving && process != user_process)) {
        return;
    }
    process->driving = false;
    process->rejected = true;
    user_process = NULL;
    trap_init();
    sched_trap_reset();
    sched_restart(process->task, &protected_serve);
}

/* A device access answered on the exit stacks. The process's frame holds its continuation, so a
 * bus error delivered there would stop the machine: the kernel's own vector serves the access. */
static bool fast_device(PProcess *process)
{
    bool done;

    if (process->frame[PFRAME_FAULT_ADDRESS] < 0xF0000000u) {
        return false;
    }
    __builtin_settvec(trap_frame, &KernelTrap);
    done = protected_fast_device(process);
    __builtin_settvec(process->frame, &ProtectedExit);
    return done;
}

/* The exit the kernel cannot answer on the frame: frees the trap vector for the kernel's own
 * (trap.c) and restarts the task in protected_serve, the continuation left in its frame. A
 * supervisor trap cannot arrive here unless the kernel faults between installing the user exit
 * vector and RESUME, which is a kernel bug. */
static void exit_to_task(PProcess *process, uint32_t status)
{
    if (process == NULL || (status & MMU_STATUS_USER) == 0 || process->task != sched_current()) {
        Panic("ProtectedExit: a trap outside user mode");
    }
    /* sched_restart installs a fresh supervisor tuple. Save HP before that
     * happens. Only CONS can change the user tuple, and only its cursor.
     * The fast syscall returns directly with the live tuple undisturbed. */
    process->pairs[1] = __builtin_rdctx(9);
    user_process = NULL;
    process->status = status;
    trap_init();
    PPROBE(PPROBE_VECTOR);
    sched_restart(process->task, &protected_serve);
}

/* The user exit vector, entered by trap delivery into the user process's frame, on the exit
 * stacks with interrupts off and the lock level protected_enter took. A system call that needs
 * no task context is answered in the frame, which RESUME then frees: the vector, ROOT and both
 * TLBs stay as they are, and an interrupt that arrived meanwhile is taken at the user PC as a
 * fresh exit. Every other exit is served by the task. */
void ProtectedExit(void)
{
    uint32_t status = __builtin_rdctx_mmu(MMU_STATUS);
    PProcess *process = user_process;

    PPROBE(PPROBE_EXIT);
    if (status == MMU_STATUS_SYSCALL && process != NULL && protected_fast_syscall(process->frame)) {
        PPROBE(PPROBE_RESUME);
        pprobe_finish();
        __builtin_wrctx_mmu(MMU_RESUME, (uint32_t)process->frame);
    }
    if (process && (status & MMU_STATUS_USER) && process->task == sched_current()) {
        process->status = status;
        if (fast_device(process) || protected_instruction(process)) {
            __builtin_wrctx_mmu(MMU_RESUME, (uint32_t)process->frame);
        }
    }
    exit_to_task(process, status);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
