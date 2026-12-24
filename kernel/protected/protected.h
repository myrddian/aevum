/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_KERNEL_PROTECTED_H
#define AEVUM_KERNEL_PROTECTED_H

/* Protected programs on stack-v6-mmu. See spec/abi/kernel-v18.md. */

#include "../kernel.h"
#include "../elf.h"
#include "probe.h"

/* Words of the protected profile's 340-byte trap frame (spec/isa/native-v6.md). Words 0 to 19
 * keep their v5.1 meaning; the live operand count follows, then the operands, oldest first. */
enum {
    PFRAME_STATUS,
    PFRAME_REASON,
    PFRAME_PC,
    PFRAME_NPC,
    PFRAME_DSP,
    PFRAME_RSP,
    PFRAME_FP,
    PFRAME_DS_LIMIT,
    PFRAME_DS_BASE,
    PFRAME_RS_LIMIT,
    PFRAME_RS_BASE,
    PFRAME_IE,
    PFRAME_FAULT_ADDRESS,
    PFRAME_TRAP_DS_LIMIT,
    PFRAME_TRAP_DS_BASE,
    PFRAME_TRAP_DSP,
    PFRAME_TRAP_RS_LIMIT,
    PFRAME_TRAP_RS_BASE,
    PFRAME_TRAP_RSP,
    PFRAME_REFUSAL_CAUSE,
    PFRAME_COUNT,
    PFRAME_OPERANDS,
    PFRAME_WORDS = PFRAME_OPERANDS + 64
};

/* The CPU control selectors (fpga/processor/split/mmu.md#cpu-control-abi). */
#define MMU_ROOT 24
#define MMU_STATUS 25 /* read; a write is ENTER */
#define MMU_CTRL 29
#define MMU_RESUME 30
#define MMU_CTRL_ENABLE 1u
#define MMU_STATUS_USER 0x80u
#define MMU_STATUS_KIND 7u
#define MMU_STATUS_WRITE 0x08u
#define MMU_KIND_ABSENT 2u
#define MMU_KIND_TRAP 6u /* a privileged instruction or software trap, SYSCALL among them */
#define MMU_KIND_IRQ 7u
#define TRAP_SYSCALL 16u /* the frame's REASON for SYSCALL */
#define MMU_STATUS_SYSCALL (MMU_STATUS_USER | MMU_KIND_TRAP) /* SYSCALL, or another user trap */

/* Leaf and directory entry bits. */
#define PTE_V 1u
#define PTE_U 2u
#define PTE_W 4u
#define PTE_X 8u
#define PTE_FRAME 0xFFFFF000u

/* The address space of a protected program. The low fixed mappings use the first leaf.
 * Pages 0 and 1 stay unmapped. The slots keep the shim block's addresses (kernel-v2 memory map),
 * and each jumps to a 16-byte stub in the page after them. */
#define PVA_SLOTS SHIM_BLOCK_START
#define PVA_STUBS (SHIM_BLOCK_START + PAGE_SIZE)
#define PVA_IMAGE 0x00010000u
#define PVA_PARAMS 0x00300000u
#define PVA_TASK_ID 0x00310000u
#define PVA_PAIRS 0x00320000u
#define PVA_DS_LIMIT 0x00380000u
#define PVA_RS_LIMIT 0x003C0000u
#define PSTACK_PAGES 4u
#define PVA_DS_BASE (PVA_DS_LIMIT + PSTACK_PAGES * PAGE_SIZE)
#define PVA_RS_BASE (PVA_RS_LIMIT + PSTACK_PAGES * PAGE_SIZE)
#define PVA_LEAF_END 0x00400000u
#define PVA_JOBS 0x00800000u /* one leaf, 1 MiB of DATA per channel */
#define PSERVICES 256u     /* stubs: one per service number below this */
#define PPARAM_WORDS 16u   /* the words a starter passes in the parameter page */

#define PHEAP_RUNS 64u
#define PVA_BIG_IMAGE 0x01000000u
#define MMU_STATUS_FETCH 0x10u

typedef struct PRun {
    uint32_t base;
    uint32_t end;
    bool code;
} PRun;

/* A thread's private root, stacks and continuation. Its leader owns the shared runs. It lives
 * in the first page of a run the task owns, so the task's end frees it with its other pages. */
typedef struct PProcess {
    uint32_t frame[PFRAME_WORDS]; /* the continuation RESUME enters, kernel memory */
    uint32_t status;              /* the MMU status of the last user exit */
    uint32_t root;                /* the physical page directory */
    uint32_t leaf;                /* the physical leaf table of the first 4 MiB */
    uint32_t pairs[3];          /* virtual base, HP and exclusive limit, outside the trap frame */
    Task *task;
    struct PProcess *space;
    struct PProcess *lock_owner;
    uint32_t threads;
    uint32_t image, data, image_end;
    uint32_t backing, initialized;
    uint32_t locks, count;
    uint32_t saved_hp, text_bytes;
    uint32_t reply_pc;
    bool rejected;
    bool driving; /* protected_device is making an access: a bus error ends this program */
    KTrapGuard guard;
    KTrapResult caught;
    PRun runs[PHEAP_RUNS];
    uint16_t resident[1024]; /* dynamic frames per leaf */
} PProcess;

/* The protected subsystem's counters, for tests and the debugger. */
typedef struct PStats {
    uint32_t syscalls;
    uint32_t interrupts; /* user exits for an interrupt, resumed at PC */
    uint32_t terminated; /* tasks ended by an unrepaired fault or a privileged instruction */
    uint32_t unknown;    /* calls of a service number that is no export */
    uint32_t refused;    /* calls of an export that protected programs may not use */
    uint32_t faults;     /* pointer arguments refused with KERR_FAULT */
    uint32_t repaired;   /* faults on private pages, mapped and retried (repair.c) */
    uint32_t devices;    /* device accesses emulated by a driver (vxd.c) */
    uint32_t instructions; /* DI, EI and RDCTX emulated (vxd_instr.c) */
} PStats;

extern PStats protected_stats;

/* One service: the export it serves, its argument words and whether its stub drops the result
 * word the dispatcher always returns. call reads the arguments oldest first. A fast service
 * never blocks, opens no interrupt window, takes no fault and is short, so the user exit vector
 * may run it on the exit frame's stacks with interrupts off (exit.c). */
typedef struct PService {
    const void *export;
    uint8_t args;
    bool is_void;
    bool fast;
    int32_t (*call)(const uint32_t *args);
} PService;

/* vxd_instr.c: DI, EI and RDCTX of the libraries' own use, emulated. */
bool protected_instruction(PProcess *process);

/* services_graphics.c: the graphics calls, DriverRequest and SymLookup, and the request hooks
 * that protected_init installs. */
extern const PService protected_seq_services[];
extern const uint32_t protected_seq_count;
extern const PService protected_graphics_services[];
extern const uint32_t protected_graphics_service_count;
void protected_requests_init(void);

/* files.c: the file system calls, which services.c looks up with its own. */
extern const PService protected_file_services[];
extern const uint32_t protected_file_service_count;

/* process.c: starts a protected program from an ELF program object in kernel memory. */
#define SURFACE_VA(id) (0x34000000u + ((id) - 1u) * 0x100000u)
#define HISTORY_VA(id) (0x38000000u + ((id) - 1u) * 0x10000u)
bool protected_view(uint32_t va, uint32_t pa, uint32_t bytes, uint32_t flags);
void protected_unmap(PProcess *process, uint32_t va, uint32_t bytes);
#define PVA_THREAD_EXIT (PVA_SLOTS + 2048u)
int32_t protected_spawn(const uint32_t *args);
void protected_thread_start(void);
PProcess *protected_parent(void);
uint32_t protected_thread_target(void);
void protected_join(PProcess *p, PProcess *leader);
void protected_depart(PProcess *p);
void protected_cancel(uint32_t id);
void protected_publish(PProcess *leader, uint32_t va);
bool protected_pinned(PProcess *leader, uint32_t va);
bool protected_try_lock(bool acquire);
void protected_unlock_all(PProcess *p);

#define PVA_ARGS 0x00340000u
#define PVA_STRINGS (PVA_PARAMS + 256u)
int32_t protected_init(void);
int32_t protected_prepare(Task *self, const ElfObject *object, const char *name, int32_t priority,
                          uint32_t pages, const TaskArgs *args, Task **out);
extern const PService protected_print_services[];
extern const uint32_t protected_print_count;
extern const PService protected_ipc_services[];
extern const uint32_t protected_ipc_count;
extern const PService protected_console_services[];
extern const uint32_t protected_console_count;
extern const PService protected_native_services[];
extern const uint32_t protected_native_count;
extern const PService protected_launch_services[];
extern const uint32_t protected_launch_count;
int32_t protected_run(const uint32_t *object, uint32_t bytes, const char *name,
                      const uint32_t *params, uint32_t count);

/* image.c: places, links and maps the program, and builds the stub pages. */
int32_t protected_place(PProcess *process, ElfObject *object, uint32_t *entry);
int32_t protected_load(PProcess *process, const uint32_t *object, uint32_t bytes, uint32_t *entry);
uint32_t protected_slot_of(const void *export);
void protected_stubs_build(uint32_t *slots, uint32_t *stubs);

/* pages.c and services_memory.c */
extern const PService protected_memory_services[];
extern const uint32_t protected_memory_count;
bool protected_page(PProcess *process, uint32_t va, uint32_t access);
uint32_t protected_reserve(PProcess *process, uint32_t pages);
void protected_release(PProcess *process, uint32_t base);
void protected_destroy(PProcess *process);

/* pagemap.c: the process's tables, walked as the MMU walks them. */
void protected_map(PProcess *process, uint32_t va, uint32_t pa, uint32_t flags);
uint32_t protected_translate(const PProcess *process, uint32_t va, uint32_t need);

/* uaccess.c: checked copies through the running process's tables. Each returns KERR_FAULT for an
 * address range that is not wholly mapped for the user with the access it needs. */
int32_t user_check(uint32_t va, uint32_t bytes, bool write);
int32_t user_copy_in(void *dst, uint32_t va, uint32_t bytes);
int32_t user_copy_out(uint32_t va, const void *src, uint32_t bytes);
int32_t user_string_in(char *dst, uint32_t va, uint32_t max);

/* exit.c: user entry, the user exit vector and the service of each exit. */
void protected_frame_init(uint32_t *frame);
void protected_attach(PProcess *process);
PProcess *protected_current(void);
int32_t protected_task_info(int32_t id, KTaskInfo *info);
void protected_tables_changed(void);
void protected_enter(PProcess *process);
void ProtectedExit(void);

/* syscall.c and services.c: the dispatcher and the services. */
void protected_syscall(PProcess *process);
bool protected_grow(PProcess *process, uint32_t va);
bool protected_repair(PProcess *process);
bool protected_seal(PProcess *process);
bool protected_recover(PProcess *process);
bool protected_fast_syscall(uint32_t *frame);
int32_t protected_glyph_rows(const uint32_t *a);
int32_t protected_bank(const uint32_t *args);
int32_t protected_raw(const uint32_t *args);
int32_t protected_submit(const uint32_t *args);
int32_t protected_push_rows(const uint32_t *args);

/* vxd.c and vxd_sound.c: trapped devices. A driver owns bytes of device addresses from base and
 * performs a word access there for process, or refuses it by returning false. */
typedef struct PDriver {
    uint32_t base;
    uint32_t bytes;
    bool (*load)(PProcess *process, uint32_t va, uint32_t *value);
    bool (*store)(PProcess *process, uint32_t va, uint32_t value);
} PDriver;
const PDriver *protected_legacy(uint32_t va);
extern const PDriver protected_drivers[];
extern const uint32_t protected_driver_count;
bool protected_fast_device(PProcess *process);
bool protected_device(PProcess *process);
/* vxd_graphics.c: the graphics driver's pages, searched after protected_drivers. */
enum { GFX_REG_DRIVER = 2, GFX_LIST_DRIVER = 5, GFX_MAP_DRIVER = 8 };
extern const PDriver protected_graphics_drivers[];
extern const uint32_t protected_graphics_driver_count;

/* vxd_system.c: read-only system words. vxd.c: the driver owning va, or NULL. vxd_block.c: a
 * word block that faulted on a device page, finished (or advanced) in the kernel. */
extern const PDriver protected_system_drivers[];
extern const uint32_t protected_system_driver_count;
const PDriver *protected_driver_of(uint32_t va);
bool protected_read(PProcess *process, uint32_t va, uint32_t width, uint32_t *value);
bool protected_write(PProcess *process, uint32_t va, uint32_t width, uint32_t value);
bool protected_word(PProcess *process, uint32_t op);
int32_t protected_row(PProcess *p, uint32_t dst, uint32_t src, uint32_t units, uint32_t width, bool fill);
bool protected_short_move(PProcess *p, uint32_t op);
bool protected_scalar(PProcess *process, uint32_t opcode);
bool protected_block(PProcess *process, uint32_t opcode);
bool protected_rectangle(PProcess *process, uint32_t opcode);
void protected_services_init(void);
const PService *protected_service(uint32_t number);
extern const PService *protected_services[PSERVICES];
int32_t protected_service_error(uint32_t number);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
