/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Rescans. The disk is read on a thread, into the table that is not in use, so requests are answered
// from the old one meanwhile. Each caller is answered from a scan that began after it asked: one that
// asks during a scan waits for the next. Only the port's owner can reply, so the main thread takes the
// new table into use and answers.

#define RESCAN_CALLERS 8 // for one scan

static U32 rescan_running[RESCAN_CALLERS]; // the reply tokens of the scan that runs
static I32 rescan_running_count;
static U32 rescan_next[RESCAN_CALLERS];
static I32 rescan_next_count;
static Bool rescan_active;
static Bool rescan_due; // another scan was asked for while one ran
static volatile Bool rescan_done; // set by the thread, whose table is complete

static ObjClassTable *RescanTable()
{
    return classes == &class_tables[0] ? &class_tables[1] : &class_tables[0];
}

// The thread. The message only wakes the main thread, which is awake anyway if the port is full.
static U0 RescanRun()
{
    KMessage msg;

    ClassesScan(RescanTable());
    memset(&msg, 0, sizeof(msg));
    rescan_done = true;
    MsgSend(service_port, &msg, NULL);
}

// Starts a scan. Returns 0 or the error that kept its thread from starting.
static I32 RescanStart()
{
    I32 thread = TaskSpawnFn(&RescanRun, "scan", TASK_INTERACTIVE, 0);

    rescan_active = thread >= 0;
    return rescan_active ? 0 : thread;
}

// Takes a rescan request, which a post makes with token 0. Returns 0 when the caller, if there is
// one, is to be answered after the scan, or the error to answer it with now.
static I32 RescanAsk(U32 token)
{
    I32 result;

    if (!rescan_active) {
        result = RescanStart();
        if (result == 0 && token) {
            rescan_running[0] = token;
            rescan_running_count = 1;
        }
        return result;
    }
    if (token) {
        if (rescan_next_count == RESCAN_CALLERS) {
            return KERR_BUSY;
        }
        rescan_next[rescan_next_count++] = token;
    }
    rescan_due = true;
    return 0;
}

static U0 RescanAnswer(I32 result)
{
    I32 i;

    for (i = 0; i < rescan_running_count; i++) {
        Answer(rescan_running[i], result);
    }
    rescan_running_count = 0;
}

// The thread is done: its table comes into use, and the scan that is due starts.
static U0 RescanFinish()
{
    ObjClassTable *filled = RescanTable();
    I32 result;

    rescan_done = false;
    rescan_active = false;
    filled->generation = classes->generation + 1;
    classes = filled;
    RescanAnswer(classes->count);
    WatchesChanged();
    if (rescan_due) {
        rescan_due = false;
        memcpy(rescan_running, rescan_next, sizeof(rescan_next));
        rescan_running_count = rescan_next_count;
        rescan_next_count = 0;
        result = RescanStart();
        if (result != 0) {
            RescanAnswer(result);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
