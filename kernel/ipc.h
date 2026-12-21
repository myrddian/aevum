/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_IPC_H
#define CONS32_IPC_H

#include "kernel.h"

/* Called under the scheduler lock before the task's slot can be reused. */
void ipc_task_end(Task *task);
bool ipc_poll_empty(int32_t id);
void shm_task_end(Task *task);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
