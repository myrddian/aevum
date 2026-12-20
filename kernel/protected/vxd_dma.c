/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../seq_internal.h"

#include <string.h>

/* Only the kernel sees physical banks. Copy user tables before handing
 * them to the job registry. Descriptor word zero stays a DATA offset
 * until rebase_descriptors binds it to the private allocation at START. */
#define MAX_PAIRS 4096u
#define MAX_DESCRIPTORS 256u
#define DATA_BYTES 0x100000u
#define DATA_VA PVA_JOBS

/* A list must not bypass the same protected COMMIT and upload gates
 * as a direct MMIO store. The registry still checks all endpoints. */
static bool protected_list(const uint32_t *list, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++, list += 2) {
        if (list[0] >> 28 == 1u) {
            uint32_t address = list[0] | 0xF0000000u;

            if (address == 0xF005C30Cu || address == 0xF005C340u ||
                address == 0xF005C344u || address == 0xF005C348u) {
                return false;
            }
        }
    }
    return true;
}

static int32_t submit(const uint32_t *args, bool prepare)
{
    SeqConfig cfg;
    uint32_t pairs, desc, payload, total, stage;
    int32_t result;

    if (user_copy_in(&cfg, args[0], sizeof cfg) != 0) {
        return KERR_FAULT;
    }
    if (!cfg.list_count || cfg.list_count > MAX_PAIRS || cfg.descriptor_count > MAX_DESCRIPTORS ||
        cfg.data_bytes > DATA_BYTES || cfg.scratch_base || cfg.scratch_bytes ||
        ((uint32_t)cfg.list & 3u) || (cfg.descriptor_count && ((uint32_t)cfg.descriptors & 3u))) {
        return KERR_INVALID;
    }
    pairs = cfg.list_count * 8u;
    desc = cfg.descriptor_count * 16u;
    payload = prepare ? cfg.data_bytes : 0;
    total = pairs + desc + payload;
    stage = PagesTake((total + PAGE_SIZE - 1u) / PAGE_SIZE);
    if (!stage) {
        return KERR_NO_SPACE;
    }
    result = KERR_FAULT;
    if (user_copy_in((void *)stage, (uint32_t)cfg.list, pairs) == 0 &&
        user_copy_in((void *)(stage + pairs), (uint32_t)cfg.descriptors, desc) == 0 &&
        (!prepare || user_copy_in((void *)(stage + pairs + desc), args[1], payload) == 0)) {
        cfg.list = (const uint32_t *)stage;
        cfg.descriptors = (const uint32_t *)(stage + pairs);
        if (!protected_list(cfg.list, cfg.list_count)) {
            result = KERR_REFUSED;
        } else {
            result = prepare ? SeqPrepareGraphics(&cfg, (const void *)(stage + pairs + desc)) :
                               seq_open_protected(&cfg);
        }
    }
    PagesGive(stage);
    return result;
}

static int32_t open_job(const uint32_t *args)
{
    return submit(args, false);
}

static int32_t prepare_job(const uint32_t *args)
{
    return submit(args, true);
}

static int32_t start_job(const uint32_t *args)
{
    return SeqStartGraphics(args[0]);
}

static int32_t close_job(const uint32_t *args)
{
    return SeqClose(args[0]);
}

static int32_t publish(const uint32_t *args)
{
    return SeqPublish(args[0], args[1]);
}

static int32_t finish(const uint32_t *args)
{
    return SeqFinish(args[0]);
}

enum { STATUS, STOP, WAIT };

static int32_t report(const uint32_t *args, uint32_t op)
{
    SeqStatusInfo info;
    uint32_t dst = op == WAIT ? args[3] : args[1];
    int32_t result;

    if (user_check(dst, sizeof info, true) != 0) {
        return KERR_FAULT;
    }
    if (op == WAIT) {
        result = SeqWait(args[0], args[1], args[2], &info);
    } else {
        result = op == STOP ? SeqStopStatus(args[0], &info) : SeqStatus(args[0], &info);
    }
    if (result >= 0) {
        /* Never disclose the physical fault address of a kernel job. */
        info.error_address = 0;
        if (user_copy_out(dst, &info, sizeof info) != 0) {
            return KERR_FAULT;
        }
    }
    return result;
}

static int32_t status(const uint32_t *args)
{
    return report(args, STATUS);
}

static int32_t stop(const uint32_t *args)
{
    return report(args, STOP);
}

static int32_t wait_job(const uint32_t *args)
{
    return report(args, WAIT);
}

/* DATA lives on dedicated, zero-padded pages. Each bank owns one quarter
 * of the leaf. Revoke the view under the same lock as the job, including
 * on loss of the graphics claim while the owner is blocked. */
static void detach(SeqJob *job)
{
    memset(job->view, 0, (DATA_BYTES / PAGE_SIZE) * sizeof(uint32_t));
    job->view = NULL;
    protected_tables_changed();
}

static int32_t map_data(uint32_t handle, uint32_t *base, uint32_t *size)
{
    PProcess *process = protected_current();
    uint32_t *root = (uint32_t *)process->root;
    uint32_t *entry = &root[DATA_VA >> 22];
    SeqJob *job = seq_find(handle);
    uint32_t index;

    if (job == NULL || job->immutable_data) {
        return KERR_INVALID;
    }
    *size = job->bytes;
    *base = 0;
    if (!*size) {
        return 0;
    }
    if (!*entry) {
        uint32_t page = PagesTake(1);
        if (!page) {
            return KERR_NO_SPACE;
        }
        memset((void *)page, 0, PAGE_SIZE);
        *entry = page | PTE_V;
    }
    index = seq_channel_of(job);
    *base = DATA_VA + index * DATA_BYTES;
    if (job->data & (PAGE_SIZE - 1u)) {
        return KERR_INVALID;
    }
    if (!job->view) {
        job->view = (uint32_t *)(*entry & PTE_FRAME) + index * (DATA_BYTES / PAGE_SIZE);
        job->detach = &detach;
        for (uint32_t off = 0; off < job->bytes; off += PAGE_SIZE) {
            job->view[off / PAGE_SIZE] = (job->data + off) | PTE_U | PTE_W | PTE_V;
        }
        protected_tables_changed();
    }
    return 0;
}

static int32_t data(const uint32_t *args)
{
    uint32_t base, bytes;
    int32_t result;

    if (args[1] == args[2] || ((args[1] | args[2]) & 3u)) {
        return KERR_INVALID;
    }
    if (user_check(args[1], 4, true) != 0 || user_check(args[2], 4, true) != 0) {
        return KERR_FAULT;
    }
    kernel_lock();
    result = map_data(args[0], &base, &bytes);
    if (!result && (user_copy_out(args[1], &base, 4) || user_copy_out(args[2], &bytes, 4))) {
        result = KERR_FAULT;
    }
    kernel_unlock();
    return result;
}

const PService protected_seq_services[] = {
    { &SeqOpen, 1, false, false, &open_job },
    { &SeqPrepareGraphics, 2, false, false, &prepare_job },
    { &SeqStartGraphics, 1, false, false, &start_job },
    { &SeqClose, 1, false, false, &close_job },
    { &SeqStatus, 2, false, false, &status },
    { &SeqStopStatus, 2, false, false, &stop },
    { &SeqWait, 4, false, false, &wait_job },
    { &SeqData, 3, false, false, &data },
    { &SeqPublish, 2, false, false, &publish },
    { &SeqFinish, 1, false, false, &finish },
};

const uint32_t protected_seq_count = sizeof protected_seq_services / sizeof protected_seq_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
