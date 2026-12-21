/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../vcon.h"

#include <string.h>

static int32_t argument_vector(const uint32_t *a)
{
    Task *task = protected_current()->task;

    if (a[0] && user_copy_out(a[0], &task->argc, sizeof task->argc)) {
        return 0;
    }
    return task->argv ? PVA_ARGS : 0;
}

static int32_t publish_string(const char *s, uint32_t offset)
{
    uint32_t dest = PVA_STRINGS + offset;
    uint32_t bytes = strlen(s) + 1u;

    return bytes > DIR_PATH_MAX || user_copy_out(dest, s, bytes) ? 0 : (int32_t)dest;
}

static int32_t current(const uint32_t *a)
{
    (void)a;
    return publish_string(DirCurrent(), 0);
}

static int32_t release(const uint32_t *a)
{
    (void)a;
    return publish_string(KernelRelease(), DIR_PATH_MAX);
}

static int32_t session(const uint32_t *a)
{
    (void)a;
    return publish_string(SessionPath(), 2u * DIR_PATH_MAX);
}

static int32_t start_pipe(const uint32_t *a)
{
    (void)a;
    PipeStart();
    return 0;
}

static int32_t kill(const uint32_t *a)
{
    if (a[0] < 2u || a[0] >= TASK_CAPACITY) {
        return KERR_REFUSED;
    }
    return TaskKill(a[0]);
}

static int32_t run(const uint32_t *a)
{
    char path[DIR_PATH_MAX];

    if (a[1] == TASK_SYSTEM || a[1] >= TASK_PRIORITIES) {
        return KERR_REFUSED;
    }
    if ((uint32_t)user_string_in(path, a[0], sizeof path) >= sizeof path) {
        return KERR_FAULT;
    }
    return TaskRun(path, a[1]);
}

enum { WITH, PACKED, PIPE };

static int32_t launch(const uint32_t *a, uint32_t op)
{
    char path[DIR_PATH_MAX];
    uint32_t n = op == PACKED ? a[2] : (a[1] ? PAGE_SIZE : 0);
    uint32_t stage;
    int32_t result = KERR_FAULT;

    if ((uint32_t)user_string_in(path, a[0], sizeof path) >= sizeof path) {
        return KERR_FAULT;
    }
    if ((op == WITH && (a[2] == TASK_SYSTEM || a[2] >= TASK_PRIORITIES)) ||
        (op == PACKED && (a[3] == TASK_SYSTEM || a[3] >= TASK_PRIORITIES))) {
        return KERR_REFUSED;
    }
    if (n > PVA_DS_LIMIT - PVA_ARGS) {
        return KERR_INVALID;
    }
    stage = n ? PagesTake((n + PAGE_SIZE - 1u) / PAGE_SIZE) : 0;
    if (n && !stage) {
        return KERR_NO_SPACE;
    }
    if (op == PACKED) {
        if (!user_copy_in((void *)stage, a[1], n)) {
            result = TaskRunArgs(path, (const char *)stage, n, a[3], a[4], a[5]);
        }
    } else if (!n || (uint32_t)user_string_in((char *)stage, a[1], n) < n) {
        result = op == WITH ? TaskRunWith(path, (const char *)stage, a[2], a[3]) :
                              TaskRunPipe(path, (const char *)stage, a[2], a[3]);
    }
    if (stage) {
        PagesGive(stage);
    }
    return result;
}

static int32_t with_args(const uint32_t *a)
{
    return launch(a, WITH);
}

static int32_t packed(const uint32_t *a)
{
    return launch(a, PACKED);
}

static int32_t pipe_args(const uint32_t *a)
{
    return launch(a, PIPE);
}

static int32_t pipe_file(const uint32_t *a)
{
    char path[DIR_PATH_MAX];

    if ((uint32_t)user_string_in(path, a[1], sizeof path) >= sizeof path) {
        return KERR_FAULT;
    }
    return PipeToFile(a[0], path, a[2], a[3]);
}

static int32_t call_TaskWait(const uint32_t *a)
{
    return TaskWait(a[0]);
}

static int32_t call_TaskForeground(const uint32_t *a)
{
    return TaskForeground(a[0]);
}

static int32_t call_PipeCreate(const uint32_t *a)
{
    (void)a;
    return PipeCreate();
}

static int32_t call_PipeClose(const uint32_t *a)
{
    return PipeClose(a[0]);
}

static int32_t call_PipeWait(const uint32_t *a)
{
    return PipeWait(a[0], a[1]);
}

static int32_t call_PipeInput(const uint32_t *a)
{
    (void)a;
    return PipeInput();
}

static int32_t call_PipeOutput(const uint32_t *a)
{
    return PipeOutput(a[0]);
}

static int32_t call_PipeOutputAttached(const uint32_t *a)
{
    (void)a;
    return PipeOutputAttached();
}

static int32_t call_TimeEdges(const uint32_t *a)
{
    (void)a;
    return TimeEdges();
}

static int32_t call_SleepUntil(const uint32_t *a)
{
    return SleepUntil(a[0]);
}

static int32_t call_SleepEdges(const uint32_t *a)
{
    return SleepEdges(a[0]);
}

static int32_t call_BlitWait(const uint32_t *a)
{
    (void)a;
    return BlitWait();
}

static int32_t call_SoundWait(const uint32_t *a)
{
    return SoundWait(a[0]);
}

static int32_t call_SoundDspVersion(const uint32_t *a)
{
    (void)a;
    return SoundDspVersion();
}

static int32_t call_GraphicsYieldOnAcquire(const uint32_t *a)
{
    return GraphicsYieldOnAcquire(a[0]);
}

static int32_t call_GraphicsReturn(const uint32_t *a)
{
    (void)a;
    return GraphicsReturn();
}

static int32_t call_GraphicsLend(const uint32_t *a)
{
    return GraphicsLend(a[0]);
}

static int32_t call_GraphicsResume(const uint32_t *a)
{
    return GraphicsResume(a[0]);
}

static int32_t call_SceneLease(const uint32_t *a)
{
    return SceneLease(a[0]);
}

static int32_t call_SceneReturn(const uint32_t *a)
{
    (void)a;
    return SceneReturn();
}

static int32_t call_PaletteSet(const uint32_t *a)
{
    return PaletteSet(a[0], a[1]);
}

static int32_t call_ConCreate(const uint32_t *a)
{
    return ConCreate(a[0], a[1]);
}

static int32_t call_ConFree(const uint32_t *a)
{
    return ConFree(a[0]);
}

static int32_t call_ConChildren(const uint32_t *a)
{
    return ConChildren(a[0]);
}

static int32_t call_ConChanged(const uint32_t *a)
{
    /* The fast syscall vector already excludes interrupts. Read the
     * counter here without dropping that protection via kernel_unlock. */
    VConsole *console = vcon_get(a[0]);

    return console ? console->changes : 0;
}

static int32_t call_ConPush(const uint32_t *a)
{
    return ConPush(a[0], a[1]);
}

static int32_t call_ConShow(const uint32_t *a)
{
    return ConShow(a[0]);
}

static int32_t call_ConResize(const uint32_t *a)
{
    return ConResize(a[0], a[1], a[2]);
}

static int32_t call_ConCreatePixels(const uint32_t *a)
{
    return ConCreatePixels(a[0], a[1]);
}

static int32_t call_PortClose(const uint32_t *a)
{
    return PortClose(a[0]);
}

const PService protected_launch_services[] = {
    { &TaskArgv, 1, false, false, &argument_vector },
    { &KernelRelease, 0, false, false, &release },
    { &SessionPath, 0, false, false, &session },
    { &DirCurrent, 0, false, false, &current },
    { &TaskRun, 2, false, false, &run },
    { &TaskSpawnFn, 4, false, false, &protected_spawn },
    { &TaskRunWith, 4, false, false, &with_args },
    { &TaskRunArgs, 6, false, false, &packed },
    { &TaskRunPipe, 4, false, false, &pipe_args },
    { &PipeToFile, 4, false, false, &pipe_file },
    { &PipeStart, 0, true, false, &start_pipe },
    { &TaskKill, 1, false, false, &kill },
    { &TaskWait, 1, false, false, &call_TaskWait },
    { &TaskForeground, 1, false, false, &call_TaskForeground },
    { &PipeCreate, 0, false, false, &call_PipeCreate },
    { &PipeClose, 1, false, false, &call_PipeClose },
    { &PipeWait, 2, false, false, &call_PipeWait },
    { &PipeInput, 0, false, false, &call_PipeInput },
    { &PipeOutput, 1, false, false, &call_PipeOutput },
    { &PipeOutputAttached, 0, false, false, &call_PipeOutputAttached },
    { &TimeEdges, 0, false, true, &call_TimeEdges },
    { &SleepUntil, 1, false, false, &call_SleepUntil },
    { &SleepEdges, 1, false, false, &call_SleepEdges },
    { &BlitWait, 0, false, false, &call_BlitWait },
    { &SoundWait, 1, false, false, &call_SoundWait },
    { &SoundDspVersion, 0, false, false, &call_SoundDspVersion },
    { &GraphicsYieldOnAcquire, 1, false, false, &call_GraphicsYieldOnAcquire },
    { &GraphicsReturn, 0, false, false, &call_GraphicsReturn },
    { &GraphicsLend, 1, false, false, &call_GraphicsLend },
    { &GraphicsResume, 1, false, false, &call_GraphicsResume },
    { &SceneLease, 1, false, false, &call_SceneLease },
    { &SceneReturn, 0, false, false, &call_SceneReturn },
    { &PaletteSet, 2, false, false, &call_PaletteSet },
    { &ConCreate, 2, false, false, &call_ConCreate },
    { &ConFree, 1, false, false, &call_ConFree },
    { &ConChildren, 1, false, false, &call_ConChildren },
    { &ConChanged, 1, false, true, &call_ConChanged },
    { &ConPush, 2, false, false, &call_ConPush },
    { &ConShow, 1, false, false, &call_ConShow },
    { &ConResize, 3, false, false, &call_ConResize },
    { &ConCreatePixels, 2, false, false, &call_ConCreatePixels },
    { &PortClose, 1, false, false, &call_PortClose },
};

const uint32_t protected_launch_count = sizeof protected_launch_services / sizeof protected_launch_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
