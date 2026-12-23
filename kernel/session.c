/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "kernel.h"

#include <string.h>

/* Session boot (spec/abi/kernel-v1.md#session). KernelMain reads /SYS/BOOT.CFG, a text file
 * whose first line that begins `SESSION=` names the session program, and supervises that program
 * (shell.c). When the file names none, or the program is missing, cannot start, finds the system
 * full 5 times in a row or keeps ending at once, one line says so and the shell runs instead. A
 * shell that cannot run says why and leaves the machine to the idle task. Only the kernel task
 * runs this, once, at boot. A line that begins `SERVICE=` names a program that a task of its own
 * supervises beside the session, which does not wait for it. */

#define BOOT_CONFIG "/SYS/BOOT.CFG"
#define CONFIG_MAX 512u /* the bytes of the file that are read; a longer file is cut there */
#define SESSION_KEY "SESSION="
#define SERVICE_KEY "SERVICE="
#define FALLBACK "; running " SHELL_PATH "\n"

static uint8_t config[CONFIG_MAX];
static char session[DIR_PATH_MAX]; /* empty until a SESSION line names a path */
static char service[DIR_PATH_MAX]; /* likewise for a SERVICE line */

/* What /SYS/BOOT.CFG named at boot, or the shell when it named nothing. */
const char *SessionPath(void)
{
    return session[0] != 0 ? session : SHELL_PATH;
}

/* The length of the line at config[at] of the first n bytes, without its newline, any carriage
 * return or spaces at its end. *next is where the next line starts. */
static uint32_t line_length(uint32_t at, uint32_t n, uint32_t *next)
{
    uint32_t end = at;

    while (end < n && config[end] != '\n') {
        end++;
    }
    *next = end + 1;
    while (end > at && (config[end - 1] == '\r' || config[end - 1] == ' ')) {
        end--;
    }
    return end - at;
}

/* Takes the path from the first line of the first n bytes that begins with key into path, which
 * holds DIR_PATH_MAX bytes. Returns whether it named one that fits. */
static bool parse(uint32_t n, const char *key, char *path)
{
    uint32_t key_length = (uint32_t)strlen(key);
    uint32_t at = 0;

    while (at < n) {
        uint32_t next;
        uint32_t length = line_length(at, n, &next);

        if (length >= key_length && memcmp(&config[at], key, key_length) == 0) {
            length -= key_length;
            if (length == 0 || length >= DIR_PATH_MAX) {
                return false;
            }
            memcpy(path, &config[at + key_length], length);
            path[length] = 0;
            return true;
        }
        at = next;
    }
    return false;
}

/* Reads the session's path, or says why the shell runs instead, and the service's, if any. */
static void read_config(void)
{
    int32_t size = FileRead(BOOT_CONFIG, config, CONFIG_MAX);

    if (size == KERR_NOT_FOUND) {
        console_print("session: no %s" FALLBACK, BOOT_CONFIG);
    } else if (size < 0) {
        console_print("session: cannot read %s, error %d" FALLBACK, BOOT_CONFIG, size);
    } else {
        uint32_t n = (uint32_t)size < CONFIG_MAX ? (uint32_t)size : CONFIG_MAX;

        parse(n, SERVICE_KEY, service);
        if (!parse(n, SESSION_KEY, session)) {
            console_print("session: %s names no session" FALLBACK, BOOT_CONFIG);
        }
    }
}

/* Says why the program at path, whose role is "session" or "service", stopped. The line ends
 * with ending. */
static void say_ended(const char *role, const char *path, int32_t result, const char *ending)
{
    if (result == KERR_NOT_FOUND) {
        console_print("%s: no %s%s", role, path, ending);
    } else if (result == SUPERVISE_GAVE_UP) {
        console_print("%s: %s quit within a second %u times%s", role, path, SUPERVISE_QUICK_ENDS,
                      ending);
    } else {
        console_print("%s: %s did not start, error %d%s", role, path, result, ending);
    }
}

/* Says why the shell stopped, which leaves the machine to the idle task. */
static void say_stopped(int32_t result)
{
    if (result == KERR_NOT_FOUND) {
        console_print("error: no %s\n", SHELL_PATH);
    } else if (result == SUPERVISE_GAVE_UP) {
        console_print("error: %s ended %u times in a row within a second; not restarting it\n",
                      SHELL_PATH, SUPERVISE_QUICK_ENDS);
    } else {
        console_print("error: %s did not start, error %d\n", SHELL_PATH, result);
    }
}

/* The service's own task: supervises it until supervision gives up, and says why. */
static void run_service(void)
{
    say_ended("service", service, kernel_supervise(service, SUPERVISE_QUICK_ENDS, false), "\n");
}

/* Whether live task id supervises the service, so TaskKill refuses it. Once it has ended, a later
 * task that takes its id is an ordinary task. */
bool session_service_supervisor(int32_t id)
{
    return kernel_task_table[id].entry == (uint32_t)&run_service;
}

/* Starts the service that /SYS/BOOT.CFG named, if any, without waiting for it. */
static void start_service(void)
{
    int32_t id;

    if (service[0] == 0) {
        return;
    }
    id = task_spawn(&run_service, "service", TASK_SYSTEM, 0);
    if (id < 0) {
        console_print("service: did not start, error %d\n", id);
    }
}

void kernel_run_session(void)
{
    bool workspace_available = workspace_init();

    console_print("boot: starting session\n");
    read_config();
    if (workspace_available) {
        console_print("boot: guest workspace interface ready\n");
    }
    console_print("boot: launching %s\n", SessionPath());
    start_service();
    if (strcmp(SessionPath(), SHELL_PATH) != 0) {
        say_ended("session", SessionPath(),
                  kernel_supervise(SessionPath(), SUPERVISE_QUICK_ENDS, true), FALLBACK);
    }
    say_stopped(kernel_supervise(SHELL_PATH, 0, true));
    if (workspace_available) {
        task_serve_workspace();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
