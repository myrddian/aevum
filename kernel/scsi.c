/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "scsi.h"

#include "fs.h"
#include "seq_internal.h"

/* The adapter's driver. A command runs from the idle state under the disk lock, waits for each
 * state change with the disk IRQ wait, moves blocks through the shared buffer at each data state,
 * and releases the adapter before the lock goes, so the next owner finds it idle. The buffer is
 * never touched while the adapter is busy, which the adapter refuses. */

enum { STATE_IDLE, STATE_BUSY, STATE_DONE, STATE_TIMEOUT, STATE_DATA };
enum { ISSUE_START = 1, ISSUE_CONTINUE = 2, ISSUE_RELEASE = 3 };
enum { STATUS_GOOD = 0, STATUS_BUSY = 8 };
enum { OP_TEST_UNIT_READY = 0x00, OP_REQUEST_SENSE = 0x03, OP_INQUIRY = 0x12 };
enum { OP_READ_CAPACITY = 0x25, OP_READ = 0x28, OP_WRITE = 0x2a };
enum { SENSE_NOT_READY = 2, SENSE_ILLEGAL_REQUEST = 5, SENSE_UNIT_ATTENTION = 6 };
#define BLOCK_WORDS 128u /* 512 / 4, written out: cons32cc folds no constants */
#define SENSE_BYTES 18u

ScsiSense scsi_sense;
static volatile uint32_t *const buffer = (volatile uint32_t *)CONS32_DISK_BUFFER;

/* One command: its target and CDB, and what moves through the buffer. Byte n of the CDB is bits
 * 8(n mod 4)+7 to 8(n mod 4) of word n / 4. */
typedef struct Request {
    uint32_t target;
    uint32_t cdb[3];
    uint32_t *out;       /* the blocks read, or the response's words */
    const uint32_t *in;  /* the blocks written */
    uint32_t blocks;     /* blocks READ(10) or WRITE(10) moves, else 0 */
    uint32_t reply;      /* words of a response copied to out on GOOD */
} Request;

static void cdb6(Request *request, uint32_t opcode, uint32_t length)
{
    request->cdb[0] = opcode;
    request->cdb[1] = length;
    request->cdb[2] = 0;
}

/* READ(10), WRITE(10) and READ CAPACITY(10): the LBA in bytes 2-5, the length in bytes 7-8. */
static void cdb10(Request *request, uint32_t opcode, uint32_t lba, uint32_t length)
{
    request->cdb[0] = opcode | (lba >> 24 & 0xffu) << 16 | (lba >> 16 & 0xffu) << 24;
    request->cdb[1] = (lba >> 8 & 0xffu) | (lba & 0xffu) << 8 | (length >> 8 & 0xffu) << 24;
    request->cdb[2] = length & 0xffu;
}

static uint32_t start(const Request *request)
{
    *CONS32_SCSI_TARGET = request->target;
    *CONS32_SCSI_CDB0 = request->cdb[0];
    *CONS32_SCSI_CDB1 = request->cdb[1];
    *CONS32_SCSI_CDB2 = request->cdb[2];
    *CONS32_SCSI_ISSUE = ISSUE_START;
    return disk_settle(CONS32_SCSI_STATE);
}

static void copy_out(uint32_t *out, uint32_t words)
{
    uint32_t first = 0;
#if __CONS32_PROFILE__
    if (!((uint32_t)out & 3u) && !fs_check_buffer(out, words * 4u)) {
        first = words - __builtin_movew(out, buffer, words);
    }
#endif
    for (uint32_t i = first; i < words; i++) {
        out[i] = buffer[i];
    }
}

static void copy_in(const uint32_t *in)
{
    for (uint32_t i = 0; i < BLOCK_WORDS; i++) {
        buffer[i] = in[i];
    }
}

/* Runs the command to its end and returns the final state. A READ copies each block out at its
 * data state, the last one when the command is done; a WRITE fills the buffer before the start
 * and at each data state. */
static uint32_t transfer(const Request *request)
{
    uint32_t block = 0;
    if (request->in != NULL) {
        copy_in(request->in);
    }
    uint32_t state = start(request);
    while (request->blocks != 0 && (state == STATE_DATA || state == STATE_DONE)) {
        if (state == STATE_DONE && *CONS32_SCSI_STATUS != STATUS_GOOD) {
            break;
        }
        if (request->out != NULL) {
            copy_out(request->out + block * BLOCK_WORDS, BLOCK_WORDS);
        }
        if (state == STATE_DONE) {
            break;
        }
        block++;
        if (request->in != NULL) {
            copy_in(request->in + block * BLOCK_WORDS);
        }
        *CONS32_SCSI_ISSUE = ISSUE_CONTINUE;
        state = disk_settle(CONS32_SCSI_STATE);
    }
    return state;
}

/* Fetches the target's sense into scsi_sense after a CHECK CONDITION. */
static void fetch_sense(uint32_t target)
{
    Request request = {target, {0, 0, 0}, NULL, NULL, 0, 0};
    cdb6(&request, OP_REQUEST_SENSE, SENSE_BYTES);
    scsi_sense.key = 0;
    scsi_sense.asc = 0;
    scsi_sense.ascq = 0;
    if (start(&request) == STATE_DONE && *CONS32_SCSI_STATUS == STATUS_GOOD) {
        scsi_sense.key = (uint8_t)(buffer[0] >> 16 & 0xfu);
        scsi_sense.asc = (uint8_t)(buffer[3] & 0xffu);
        scsi_sense.ascq = (uint8_t)(buffer[3] >> 8 & 0xffu);
    }
}

static int32_t outcome(const Request *request, uint32_t state)
{
    if (state == STATE_TIMEOUT) {
        return KERR_NOT_FOUND;
    }
    uint32_t status = *CONS32_SCSI_STATUS;
    if (state == STATE_DONE && status == STATUS_GOOD) {
        if (request->blocks == 0 && request->reply != 0) {
            copy_out(request->out, request->reply);
        }
        return 0;
    }
    if (state != STATE_DONE || status == STATUS_BUSY) {
        return state == STATE_DONE ? KERR_BUSY : KERR_IO;
    }
    fetch_sense(request->target);
    if (scsi_sense.key == SENSE_NOT_READY) {
        return KERR_NOT_FOUND;
    }
    return scsi_sense.key == SENSE_ILLEGAL_REQUEST ? KERR_INVALID : KERR_IO;
}

/* Only the file owner may wait on a DMA job. The scheduler defers
 * teardown through fs_leave. Before acceptance a busy channel may
 * fall back to the CPU. Never replay a command after acceptance. */
static int32_t submit(const Request *request)
{
#if __CONS32_PROFILE__
    if (request->blocks >= 2 && seq_system_available(SEQ_AUTH_DISK) &&
        sched_can_block_locked() && fs_call_active(sched_current())) {
        uint32_t cdb = request->cdb[1];
        uint32_t lba = ((cdb & 255u) << 8) | ((cdb >> 8) & 255u);
        uint32_t target = 0x80000000u | (request->target << 16) | lba;
        uint32_t data = (uint32_t)request->out;
        if (request->in) {
            data = (uint32_t)request->in;
            target |= 0x40000000u;
        }
        int32_t handle = KERR_INVALID;
        if (request->target < SCSI_DISKS && !(request->cdb[0] >> 16)) {
            handle = seq_system_open(SEQ_AUTH_DISK, target, data, request->blocks * SECTOR_BYTES);
        }
        if (handle > 0) {
            SeqStatusInfo status;
            uint32_t events = SEQ_EVENT_DONE | SEQ_EVENT_CANCELLED | SEQ_EVENT_ERROR;
            kernel_unlock();
            int32_t wait = SeqWait(handle, events, 0xffffffffu, &status);
            kernel_lock();
            SeqClose(handle);
            uint32_t state = disk_settle(CONS32_SCSI_STATE);
            if (wait || status.state != 9 || status.progress != request->blocks * BLOCK_WORDS) {
                if (state != STATE_DONE || *CONS32_SCSI_STATUS == STATUS_GOOD) {
                    return KERR_IO;
                }
            }
            return outcome(request, state);
        }
    }
#endif
    return outcome(request, transfer(request));
}

/* Runs request under the disk lock with the v9 controller idle, retrying only discovery
 * commands after a unit attention, and leaves the adapter idle. */
static int32_t run(const Request *request)
{
    if (!machine_adapter) {
        return KERR_NOT_FOUND;
    }
    bool acquired = disk_lock();
    int32_t result = disk_idle_locked();
    /* A task that died inside a command may have left it running or between blocks. */
    if (result == 0 && disk_settle(CONS32_SCSI_STATE) == STATE_DATA) {
        *CONS32_SCSI_ISSUE = ISSUE_RELEASE;
    }
    scsi_sense.key = 0;
    if (request->blocks && volume_stale(request->target)) {
        result = KERR_IO;
    }
    if (result == 0) {
        result = submit(request);
    }
    if (result != 0 && scsi_sense.key == SENSE_UNIT_ATTENTION) {
        volume_changed(request->target);
        if (!request->blocks) {
            result = outcome(request, transfer(request));
        }
    }
    *CONS32_SCSI_ISSUE = ISSUE_RELEASE;
    disk_unlock(acquired);
    return result;
}

int32_t scsi_test_unit_ready(uint32_t target)
{
    Request request = {target, {0, 0, 0}, NULL, NULL, 0, 0};
    cdb6(&request, OP_TEST_UNIT_READY, 0);
    return run(&request);
}

int32_t scsi_inquiry(uint32_t target, uint8_t *data)
{
    uint32_t words[9];
    Request request = {target, {0, 0, 0}, words, NULL, 0, 9};
    cdb6(&request, OP_INQUIRY, SCSI_INQUIRY_BYTES);
    int32_t result = run(&request);
    for (uint32_t i = 0; result == 0 && i < SCSI_INQUIRY_BYTES; i++) {
        data[i] = (uint8_t)(words[i / 4] >> 8 * (i % 4));
    }
    return result;
}

int32_t scsi_capacity(uint32_t target, uint32_t *blocks)
{
    uint32_t words[2];
    Request request = {target, {0, 0, 0}, words, NULL, 0, 2};
    cdb10(&request, OP_READ_CAPACITY, 0, 0);
    int32_t result = run(&request);
    if (result == 0) {
        /* The last LBA, big-endian in bytes 0-3. */
        uint32_t last = words[0];
        uint32_t high = (last & 0xffu) << 24 | (last >> 8 & 0xffu) << 16;
        *blocks = (high | (last >> 16 & 0xffu) << 8 | last >> 24) + 1;
    }
    return result;
}

int32_t scsi_read(uint32_t target, uint32_t lba, uint32_t count, uint32_t *words)
{
    Request request = {target, {0, 0, 0}, words, NULL, count, 0};
    if (count == 0 || count > SCSI_MAX_BLOCKS) {
        return KERR_INVALID;
    }
    cdb10(&request, OP_READ, lba, count);
    return run(&request);
}

int32_t scsi_write(uint32_t target, uint32_t lba, uint32_t count, const uint32_t *words)
{
    Request request = {target, {0, 0, 0}, NULL, words, count, 0};
    if (count == 0 || count > SCSI_MAX_BLOCKS) {
        return KERR_INVALID;
    }
    cdb10(&request, OP_WRITE, lba, count);
    return run(&request);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
