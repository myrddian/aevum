/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <kernel.h>
#include <stdint.h>

#include "ptest.h"

/* The protected test program (spec/abi/kernel-v16.md), run in user mode by the protected test
 * kernel. It has no C library: every kernel call goes through its stub and SYSCALL. In the full
 * mode each check that fails exits with its own code, and all of them passing exits with
 * PTEST_PASS. In the fault mode it stores into its own read-only text, which the kernel cannot
 * repair, so the kernel ends it. */

#define PVA_PARAMS 0x00300000u
#define PVA_DS_LIMIT 0x00380000u
#define PAGE 4096u

uint32_t RawUnknown(void); /* ptest_raw.HC: SYSCALL with an unknown number, from asm */
int _start(const uint32_t *params);

/* Two pages and more, so the checks can place a buffer across a page boundary. */
static uint8_t area[3u * PAGE];

static uint8_t *straddle(uint32_t before)
{
    return (uint8_t *)((((uint32_t)area + PAGE) & ~(PAGE - 1u)) - before);
}

static int32_t same_text(const char *a, const char *b)
{
    while (*a != 0 && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/* SYSCALL round trips with no pointer: results, scalar arguments and a burst for the clocks. */
static int32_t check_scalars(void)
{
    int32_t id = TaskId();
    uint32_t i;

    if (id <= 1) {
        return 10;
    }
    for (i = 0; i < PTEST_BURST; i++) {
        if (TaskId() != id) {
            return 11;
        }
    }
    ConPutAt(0, 0, 'P', 0x1F);
    if (TimeMs() > TimeMs()) {
        return 12;
    }
    return 0;
}

/* Locals across the lower stack pages, which the kernel maps on first touch: a block fill and move
 * fault there part way and must retry exactly (ADR 0073), and a system call must write into an
 * untouched one. */
static int32_t check_stack(void)
{
    uint32_t deep[PTEST_DEEP_WORDS];
    KMemInfo *mem = (KMemInfo *)(void *)deep; /* the lowest word, on an untouched page */
    uint32_t i;

    if (MemInfo(mem) != 0 || mem->pool_pages_total == 0) {
        return 60;
    }
    __builtin_fillw(deep, 0x5A5A5A5Au, PTEST_DEEP_WORDS / 2u);
    __builtin_movew(&deep[PTEST_DEEP_WORDS / 2u], deep, PTEST_DEEP_WORDS / 2u);
    for (i = 0; i < PTEST_DEEP_WORDS; i++) {
        if (deep[i] != 0x5A5A5A5Au) {
            return 61;
        }
    }
    return 0;
}

/* Copy-in and copy-out across a page boundary, checked against the kernel task's own answers. */
static int32_t check_copies(const uint32_t *params)
{
    KTaskInfo *info = (KTaskInfo *)(void *)straddle(20);
    KMemInfo *mem = (KMemInfo *)(void *)straddle(8);
    char *path = (char *)straddle(5);
    const char *from = PTEST_PATH;
    uint32_t i;

    for (i = 0; i < sizeof(KMemInfo); i++) {
        ((uint8_t *)mem)[i] = 0xA5;
    }
    if (MemInfo(mem) != 0 || mem->pool_pages_total != params[PTEST_POOL_PAGES]) {
        return 20;
    }
    if (TaskInfo(TaskId(), info) != 0 || (int32_t)info->id != TaskId() ||
        info->entry || !same_text(info->name, "PTEST")) {
        return 21;
    }
    for (i = 0; from[i] != 0; i++) {
        path[i] = from[i];
    }
    path[i] = 0;
    if (FileSize(path) != (int32_t)params[PTEST_FILE_SIZE]) {
        return 22;
    }
    aevum_puts("protected: copy-in reached the console\n");
    return 0;
}

/* The reading file calls on PTEST_PATH, each buffer across a page boundary: a short read and a
 * read at an offset fill what they asked for and no more, and return the file's size. */
static int32_t check_file_reads(const uint32_t *params)
{
    uint8_t *whole = straddle(PTEST_READ_BYTES / 2u);
    uint8_t *part = whole + PTEST_READ_BYTES + 4u;
    int32_t size = (int32_t)params[PTEST_FILE_SIZE];
    KFileStat stat;
    uint32_t i;

    whole[PTEST_READ_BYTES] = PTEST_SENTINEL;
    part[16] = PTEST_SENTINEL;
    if (FileRead(PTEST_PATH, whole, PTEST_READ_BYTES) != size || whole[PTEST_READ_BYTES] != PTEST_SENTINEL ||
        FileReadAt(PTEST_PATH, part, 16u, 32u) != size || part[16] != PTEST_SENTINEL) {
        return 80;
    }
    for (i = 0; i < 16u; i++) {
        if (part[i] != whole[32u + i]) {
            return 81;
        }
    }
    if (FileStat(PTEST_PATH, &stat) != 0 || (int32_t)stat.size != size || stat.is_dir != 0 ||
        DirList("/BIN", part, 512u) <= 0) {
        return 82;
    }
    return FileRead(PTEST_PATH, (uint8_t *)0x00500000u, 4u) == KERR_FAULT ? 0 : 83; /* unmapped */
}

/* The writing file calls on a file of the test's own: write, append, read back, rename and
 * delete. A disk that refuses writes (the RTL bench's, which returns KERR_IO) skips them; the
 * model's disk takes them, and its script requires the line that says so. */
static int32_t check_file_writes(void)
{
    uint8_t *data = straddle(PTEST_FILE_BYTES / 2u);
    uint8_t *back = data + PTEST_FILE_BYTES;
    int32_t result;
    uint32_t i;

    for (i = 0; i < PTEST_FILE_BYTES; i++) {
        data[i] = (uint8_t)(i * 7u + 3u);
    }
    result = FileWrite(PTEST_SCRATCH, data, PTEST_FILE_BYTES - 40u);
    if (result == KERR_IO) {
        aevum_puts("protected: the disk refuses writes, file writes skipped\n");
        return 0;
    }
    if (result == 0) {
        result = FileAppend(PTEST_SCRATCH, data + PTEST_FILE_BYTES - 40u, 40u);
    }
    if (result != 0) {
        return 8400 - result; /* 84 and the kernel error */
    }
    if (FileRead(PTEST_SCRATCH, back, PTEST_FILE_BYTES) != (int32_t)PTEST_FILE_BYTES) {
        return 85;
    }
    for (i = 0; i < PTEST_FILE_BYTES; i++) {
        if (back[i] != data[i]) {
            return 86;
        }
    }
    if (FileRename(PTEST_SCRATCH, PTEST_RENAMED) != 0 || FileSize(PTEST_SCRATCH) >= 0 ||
        FileDelete(PTEST_RENAMED) != 0 || FileSize(PTEST_RENAMED) >= 0) {
        return 87;
    }
    aevum_puts("protected: file writes checked\n");
    return 0;
}

/* Pointers the kernel must refuse without following them. */
static int32_t check_bad_pointers(void)
{
    char *tail = (char *)(PVA_PARAMS + PAGE - 4u);
    uint32_t i;

    for (i = 0; i < 4u; i++) {
        tail[i] = 'X';
    }
    if (MemInfo((KMemInfo *)0x00500000u) != KERR_FAULT || MemInfo((KMemInfo *)0x1000u) != KERR_FAULT) {
        return 30;
    }
    if (MemInfo((KMemInfo *)(void *)&_start) != KERR_FAULT) {
        return 31; /* text is mapped, but read-only */
    }
    if (MemInfo((KMemInfo *)(PVA_DS_LIMIT - 8u)) != KERR_FAULT) {
        return 32; /* the second half lies in the mapped stack, the first in the guard hole */
    }
    if (FileSize(tail) != KERR_FAULT || FileSize((const char *)0x00004000u) != KERR_FAULT) {
        return 33; /* the string runs into an unmapped page, or starts in one */
    }
    if (TaskInfo(TaskId(), (KTaskInfo *)0) != KERR_FAULT) {
        return 34;
    }
    return 0;
}

/* Service numbers that are no export, exports that are refused and a wrong argument count. */
static int32_t check_refusals(const uint32_t *params)
{
    int32_t (*unknown)(void) = (int32_t (*)(void))(0x2000u + 8u * params[PTEST_UNKNOWN]);
    int32_t (*task_id_one)(int32_t) = (int32_t (*)(int32_t))(void *)&TaskId;

    if (unknown() != KERR_NO_SERVICE || (int32_t)RawUnknown() != KERR_NO_SERVICE) {
        return 40;
    }
    if (TrapGuardDevice(NULL) != KERR_REFUSED || DeviceFaultStrict(0) != KERR_REFUSED ||
        TaskKill(1) != KERR_REFUSED) {
        return 41;
    }
    if (task_id_one(5) != KERR_INVALID) {
        return 42;
    }
    return 0;
}

/* Sound registers through the trapped-device driver once the task holds the sound claim
 * (kernel/protected/vxd_sound.c): a store and a load, each emulated once. */
static int32_t check_devices(void)
{
    volatile uint32_t *resonance = (volatile uint32_t *)PTEST_SOUND_RESONANCE;

    if (DriverRequest(DRIVER_SEQUENCER, SEQ_REQUEST_STATE, 0, 0, 0) != KERR_INVALID ||
        DriverRequest(DRIVER_SOUND, SOUND_REQUEST_STEP, 0, 0, 0) != KERR_REFUSED ||
        DriverRequest(DRIVER_SOUND, SOUND_REQUEST_STEP, 8, 0, 0) != KERR_INVALID ||
        SoundAcquire() != 0) {
        return 60;
    }
    *resonance = 9u;
    if (*resonance != 9u) {
        return 61;
    }
    *resonance = 0u;
    return 0;
}

/* Input through GetEvent: the event the test kernel pushed, and the pointer opt-in of the
 * system console, which any task may set. */
static int32_t check_input(const uint32_t *params)
{
    if (GetEvent() != (int32_t)params[PTEST_EVENT]) { /* blocks until the kernel's push */
        return 70;
    }
    if (ConPointer(PTEST_CONSOLE, 1) != 0 || ConPointer(PTEST_CONSOLE, 0) != 0) {
        return 71;
    }
    return 0;
}

/* A computation long enough for timer interrupts to preempt it in user mode. */
static int32_t check_interrupts(const uint32_t *params)
{
    uint32_t start = TimeMs();

    while (TimeMs() - start < PTEST_SPIN_MS) {
        if (ptest_spin(PTEST_SPIN_STEPS) != params[PTEST_SPIN]) {
            return 50;
        }
    }
    return 0;
}

/* Check both the resident snapshot and a short console delta. The first two
 * rows cross a page boundary. No byte of the clipped third row may change. */
static int32_t check_snapshots(void)
{
    KTaskInfo task;
    ConRowsInfo rows;
    uint8_t *cells = straddle(6);
    int32_t x = -1, y = -1;
    int32_t id = ConCreate(4, 3);

    if (TaskInfo(TaskId(), &task) || task.entry || (int32_t)task.id != TaskId() ||
        TaskInfo(-1, &task) != KERR_INVALID || (int32_t)task.id != TaskId()) {
        return 101;
    }
    if (id < 0 || ConCursor(id, &x, &y) || x || y || ConCursor(-1, &x, &y) != KERR_INVALID) {
        return 102;
    }
    for (uint32_t i = 0; i < 24; i++) {
        cells[i] = 0xA5;
    }
    rows.all = 1;
    rows.since = 0;
    if (ConRows(id, cells, 23, &rows) != 24 || rows.rows[0] != 3 || rows.rows[1] ||
        cells[0] == 0xA5 || cells[8] == 0xA5 || cells[16] != 0xA5 || cells[22] != 0xA5) {
        return 103;
    }
    rows.all = 0;
    cells[0] = 0xA5;
    if (ConRows(id, cells, 24, &rows) != 24 || rows.rows[0] || rows.rows[1] ||
        cells[0] != 0xA5 || ConFree(id)) {
        return 104;
    }
    return 0;
}

static int32_t run_checks(const uint32_t *params)
{
    int32_t result = check_scalars();

    if (result == 0) {
        result = check_stack();
    }
    if (result == 0) {
        result = check_copies(params);
    }
    if (result == 0) {
        result = check_snapshots();
    }
    if (result == 0) {
        result = check_file_reads(params);
    }
    if (result == 0) {
        result = check_file_writes();
    }
    if (result == 0) {
        result = check_bad_pointers();
    }
    if (result == 0) {
        result = check_refusals(params);
    }
    if (result == 0) {
        result = check_devices();
    }
    if (result == 0) {
        result = check_input(params);
    }
    if (result == 0) {
        result = check_interrupts(params);
    }
    if (result == 0) {
        result = ptest_graphics(params); /* last: it holds the graphics claim until the exit */
    }
    return result == 0 ? PTEST_PASS : result;
}

uint32_t RawPair(uint32_t car_word, uint32_t cdr_word);
uint32_t RawCar(uint32_t pair);

/* Both tasks see the same pair addresses but store different cars. Exercise
 * a fast syscall, a restart and another allocation after each switch. */
static int32_t check_pairs(void)
{
    uint32_t id = TaskId();
    uint32_t previous = 0;
    uint32_t i;

    for (i = 0; i < 8; i++) {
        uint32_t pair = RawPair(id + i, previous);

        if (pair != 0x00320001u + i * 8u || TaskId() != id) {
            return 81;
        }
        TaskYield();
        if (RawCar(pair) != id + i || *(uint32_t *)(pair + 3u) != previous) {
            return 82;
        }
        previous = pair;
    }
    return PTEST_PASS;
}

static volatile uint32_t ptest_sink;

/* An access to a register that no device has, which must end this program and nothing else. */
static int32_t touch_absent(uint32_t mode, uint32_t address)
{
    if (GraphicsAcquire() != 0 || SoundAcquire() != 0) {
        return 5;
    }
    if (mode == PTEST_ABSENT_STORE) {
        *(volatile uint32_t *)address = 1u;
    } else if (mode == PTEST_ABSENT_LOAD) {
        ptest_sink = *(volatile uint32_t *)address;
    } else {
        ptest_sink = *(volatile uint8_t *)address;
    }
    return 6;
}

int _start(const uint32_t *params)
{
    if (params[PTEST_MODE] >= PTEST_ABSENT_STORE) {
        TaskExit(touch_absent(params[PTEST_MODE], params[PTEST_ADDRESS]));
    }
    if (params[PTEST_MODE] == PTEST_BANK) {
        *(volatile uint32_t *)0xF005E124u = 1u; /* START may only come from an admitted job */
        TaskExit(4);
    }
    if (params[PTEST_MODE] == PTEST_PAIRS) {
        TaskExit(check_pairs());
    }
    if (params[PTEST_MODE] == PTEST_FAULT) {
        *(volatile uint32_t *)(void *)&_start = 0;
        TaskExit(2);
    }
    if (params[PTEST_MODE] == PTEST_DEVICE) {
        TaskExit((int32_t)*(volatile uint32_t *)PTEST_SOUND_STATUS);
    }
    if (params[PTEST_MODE] == PTEST_COMMIT) {
        *(volatile uint32_t *)PTEST_GFX_COMMIT = 1u; /* only GraphicsCommit may */
        TaskExit(3);
    }
    TaskExit(run_checks(params));
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
