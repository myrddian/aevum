/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* The task owns the control, backing and stack runs. First-touch frames are
 * held by the page tables until PagesGive or task release (pages.c).
 *
 * The slot and stub pages are shared, read-only and executable, and made once at
 * protected_init. Nothing else is mapped: no kernel page, no device and no other process. */

#define CONTROL_PAGES 3u
#define STACK_RUN_PAGES 5u

/* What a starter asked of a protected task, read once by the task as it starts. */
typedef struct PRequest {
    const uint32_t *object;
    uint32_t bytes;
    uint32_t count;
    uint32_t heap;
    uint32_t arg_bytes;
    uint32_t params[PPARAM_WORDS];
} PRequest;

static PRequest requests[TASK_CAPACITY];
/* The private file run moves with the validated section offsets. No
 * pointers into the parent's stack or validation scratch survive. */
static ElfObject images[TASK_CAPACITY];
static uint32_t slot_page; /* the shared slot and stub pages, 0 until protected_init */

/* Makes the stub pages, arms user entry and installs nothing else: the kernel's trap vector stays
 * until a protected task enters user mode. Call it once, from a kernel task, on stack-v6-mmu. */
int32_t protected_init(void)
{
    if (slot_page != 0) {
        return 0;
    }
    if (sizeof(PProcess) > PAGE_SIZE || kernel_export_count > PSERVICES) {
        return KERR_NO_SPACE;
    }
    protected_services_init();
    protected_requests_init();
    kernel_lock();
    slot_page = PagesAlloc(2u);
    kernel_unlock();
    if (slot_page == 0) {
        return KERR_NO_SPACE;
    }
    protected_stubs_build((uint32_t *)slot_page, (uint32_t *)(slot_page + PAGE_SIZE));
    __builtin_wrctx_mmu(MMU_CTRL, MMU_CTRL_ENABLE);
    return 0;
}

/* The control run: the record, then the directory, whose first entry names the leaf table. */
static PProcess *make_control(void)
{
    uint32_t base = PagesTake(CONTROL_PAGES);
    PProcess *process = (PProcess *)base;

    if (base == 0) {
        return NULL;
    }
    memset((void *)base, 0, CONTROL_PAGES * PAGE_SIZE);
    process->space = process;
    process->root = base + PAGE_SIZE;
    process->leaf = base + 2u * PAGE_SIZE;
    ((uint32_t *)process->root)[0] = process->leaf | PTE_V;
    protected_map(process, PVA_SLOTS, slot_page, PTE_X);
    protected_map(process, PVA_STUBS, slot_page + PAGE_SIZE, PTE_X);
    return process;
}

/* The stack run: the top page of each stack and the parameter page, with guard holes around each
 * stack's range. The return stack starts with the TaskExit slot, so a return from the entry exits
 * with the result. */
static int32_t make_stacks(PProcess *process, const PRequest *request)
{
    uint32_t base = PagesTake(STACK_RUN_PAGES);
    uint32_t returns = base + PAGE_SIZE;
    uint32_t params = returns + PAGE_SIZE;

    if (base == 0) {
        return KERR_NO_SPACE;
    }
    memset((void *)base, 0, STACK_RUN_PAGES * PAGE_SIZE);
    protected_map(process, PVA_DS_BASE - PAGE_SIZE, base, PTE_W);
    protected_map(process, PVA_RS_BASE - PAGE_SIZE, returns, PTE_W);
    protected_map(process, PVA_PARAMS, params, PTE_W);
    protected_map(process, PVA_PAIRS, params + PAGE_SIZE, PTE_W);
    /* Private, read-only, non-executable. No writable alias. Only the
     * scheduler owns identity and all device requests check the live task. */
    *(uint32_t *)(params + 2u * PAGE_SIZE) = TaskId();
    protected_map(process, PVA_TASK_ID, params + 2u * PAGE_SIZE, 0);
    process->pairs[0] = PVA_PAIRS;
    process->pairs[1] = PVA_PAIRS;
    process->pairs[2] = PVA_PAIRS + PAGE_SIZE;
    memcpy((void *)params, request->params, request->count * 4u);
    *(uint32_t *)(params - 4u) = request->object ? protected_slot_of(&TaskExit) : PVA_THREAD_EXIT;
    return 0;
}

/* The first continuation: the entry with one live operand, the parameter page's address, the
 * stacks empty but for the exit return and interrupts enabled. */
static void first_frame(PProcess *process, uint32_t entry)
{
    uint32_t *frame = process->frame;

    frame[PFRAME_PC] = entry;
    frame[PFRAME_NPC] = entry;
    frame[PFRAME_DSP] = PVA_DS_BASE;
    frame[PFRAME_DS_LIMIT] = PVA_DS_LIMIT;
    frame[PFRAME_DS_BASE] = PVA_DS_BASE;
    frame[PFRAME_RSP] = PVA_RS_BASE - 4u;
    frame[PFRAME_FP] = PVA_RS_BASE;
    frame[PFRAME_RS_LIMIT] = PVA_RS_LIMIT;
    frame[PFRAME_RS_BASE] = PVA_RS_BASE;
    frame[PFRAME_IE] = 1;
    frame[PFRAME_COUNT] = 1;
    frame[PFRAME_OPERANDS] = PVA_PARAMS;
    protected_frame_init(frame);
}

/* Copy just the argument run, including the trailing NULL, into zeroed
 * private pages. No physical pointers appear in the user's argv. */
static int32_t user_arguments(PProcess *process, uint32_t bytes)
{
    Task *task = sched_current();
    uint32_t pages = (bytes + PAGE_SIZE - 1u) / PAGE_SIZE;
    uint32_t base = PagesTake(pages);
    uint32_t *words = (uint32_t *)base;
    uint32_t i;

    if (!base) {
        return KERR_NO_SPACE;
    }
    memset(words, 0, pages * PAGE_SIZE);
    memcpy(words, task->argv, bytes);
    for (i = 0; i < (uint32_t)task->argc; i++) {
        words[i] = PVA_ARGS + (words[i] - (uint32_t)task->argv);
    }
    for (i = 0; i < pages; i++) {
        protected_map(process, PVA_ARGS + i * PAGE_SIZE, base + i * PAGE_SIZE, PTE_W);
    }
    return 0;
}

/* Spawned threads enter with no operands and return through the zero
 * exit stub. All physical control and stack runs belong to this task. */
void protected_thread_start(void)
{
    PProcess *leader = protected_parent();
    PProcess *p = make_control();
    PRequest empty;

    memset(&empty, 0, sizeof empty);
    if (!p || make_stacks(p, &empty)) {
        TaskExit(KERR_NO_SPACE);
    }
    first_frame(p, protected_thread_target());
    p->frame[PFRAME_COUNT] = 0;
    kernel_lock();
    protected_join(p, leader);
    protected_attach(p);
    kernel_unlock();
    protected_enter(p);
}

/* Every protected program starts here, on its own stack slot. A process it cannot build ends it
 * with the error as its exit code. */
static void protected_start(void)
{
    const PRequest *request = &requests[sched_current()->entry->id];
    PProcess *process = make_control();
    uint32_t entry = 0;
    int32_t result = process != NULL ? 0 : KERR_NO_SPACE;

    if (result == 0 && request->arg_bytes) {
        result = protected_place(process, &images[sched_current()->entry->id], &entry);
    } else if (result == 0) {
        result = protected_load(process, request->object, request->bytes, &entry);
    }
    if (result == 0) {
        result = make_stacks(process, request);
    }
    if (result != 0) {
        TaskExit(result);
    }
    if (request->arg_bytes) {
        Task *task = sched_current();

        kernel_lock();
        PagesFree((uint32_t)task->load_file, task->load_file_pages);
        task->load_file = NULL;
        task->load_file_pages = 0;
        kernel_unlock();
        if (user_arguments(process, request->arg_bytes) != 0) {
            TaskExit(KERR_NO_SPACE);
        }
    }
    if (!protected_reserve(process, request->heap ? request->heap : DEFAULT_HEAP_PAGES)) {
        TaskExit(KERR_NO_SPACE);
    }
    first_frame(process, entry);
    if (request->arg_bytes) {
        process->frame[PFRAME_COUNT] = 0;
    }
    protected_attach(process);
    protected_enter(process);
}

/* The loader owns the input until task_prepare succeeds. On failure
 * after that point load_task_end releases the child's file run. */
int32_t protected_prepare(Task *self, const ElfObject *object, const char *name, int32_t priority,
                          uint32_t pages, const TaskArgs *args, Task **out)
{
    int32_t id;
    uint32_t bytes = args_bytes(args);

    /* The initial libc arena must fit the machine. Later PagesTake
     * reservations can span the full sparse virtual heap. */
    if (bytes > PVA_DS_LIMIT - PVA_ARGS || pages > pool_pages()) {
        return KERR_NO_SPACE;
    }
    id = task_prepare(&protected_start, (uint32_t)&protected_start, name, priority, 0, args, out);
    if (id >= 0) {
        Task *task = *out;
        PRequest *request = &requests[id];

        memset(request, 0, sizeof *request);
        request->object = (const uint32_t *)self->load_file;
        memcpy(&images[id], object, sizeof *object);
        request->heap = pages;
        /* Publish the initial reservation to the debugger. Backing
         * frames remain demand allocated in the private page table. */
        task->entry->heap_pages = pages;
        request->arg_bytes = bytes;
        task->load_file = self->load_file;
        task->load_file_pages = self->load_file_pages;
        self->load_file = NULL;
        self->load_file_pages = 0;
    }
    return id;
}

/* Starts the program object of bytes bytes at object, which must stay in place until the task
 * has started, as a protected task named name at interactive priority. Its entry receives the
 * address of a private page that starts with count words of params. Returns the task id or an
 * error. */
int32_t protected_run(const uint32_t *object, uint32_t bytes, const char *name,
                      const uint32_t *params, uint32_t count)
{
    Task *task;
    int32_t id;

    if (slot_page == 0 || object == NULL || count > PPARAM_WORDS) {
        return KERR_INVALID;
    }
    kernel_lock();
    id = task_prepare(&protected_start, (uint32_t)&protected_start, name, TASK_INTERACTIVE, 0,
                      NULL, &task);
    if (id >= 0) {
        PRequest *request = &requests[id];

        memset(request, 0, sizeof *request);
        request->object = object;
        request->bytes = bytes;
        request->count = count;
        memcpy(request->params, params, count * 4u);
        task_start(task);
    }
    kernel_unlock();
    return id;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
