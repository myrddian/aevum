/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "fs.h"
#include "scsi.h"
#include <string.h>

/* ADR 0074. Mount names occupy the system root only. A single-disk
 * machine retains its physical HOME and BOOT directories. The root is
 * chosen at boot so a later media change never redirects absolute paths. */
static const char *names[SCSI_DISKS] = {
    "BOOT", "", "HOME", "DISK3", "DISK4", "DISK5", "DISK6", "DISK7", "DISK8", "DISK9"
};
static uint32_t ready;
static uint32_t changed;
static uint32_t capacity[SCSI_DISKS];
uint32_t volume_root;
uint32_t volume_active;

const char *volume_name(uint32_t target)
{
    return target < SCSI_DISKS && target != volume_root && (ready & (1u << target)) ? names[target] : NULL;
}

uint32_t volume_target(const uint8_t *name)
{
    if (ready & ~(1u << volume_root)) {
        for (uint32_t i = 0; i < SCSI_DISKS; i++) {
            const char *mount = volume_name(i);
            if (mount) {
                uint8_t padded[NAME_BYTES];
                memset(padded, 0, sizeof padded);
                memcpy(padded, mount, strlen(mount));
                if (entry_name_equal(padded, name)) {
                    return i;
                }
            }
        }
    }
    return volume_root;
}

void volume_resolve(KPath *path)
{
    path->target = path->count ? volume_target(path->names[0]) : volume_root;
    if (path->target != volume_root) {
        path->count--;
        if (!path->count) {
            path->creatable = false;
        } else {
            memmove(path->names, path->names + 1, path->count * NAME_BYTES);
        }
    }
}

bool volume_stale(uint32_t target)
{
    return target < SCSI_DISKS && (changed & (1u << target));
}

/* Never reload the FAT from inside a transfer. Its caller may still
 * hold cluster numbers and dirty sectors from the previous medium. */
void volume_changed(uint32_t target)
{
    if (target < SCSI_DISKS && (ready & (1u << target))) {
        changed |= 1u << target;
        dir_forget();
    }
}

uint32_t volume_sectors(void)
{
    return capacity[volume_active];
}

int32_t volume_select(uint32_t target)
{
    if (target >= SCSI_DISKS) {
        return KERR_INVALID;
    }
    if (!(ready & (1u << target))) {
        return KERR_NOT_FOUND;
    }
    /* Consume a pending UNIT ATTENTION before resolving any cluster.
     * A swap later in this operation aborts it without replaying writes. */
    if (machine_adapter && scsi_test_unit_ready(target)) {
        return KERR_IO;
    }
    if (volume_stale(target)) {
        if (scsi_capacity(target, &capacity[target])) {
            return KERR_IO;
        }
        changed &= ~(1u << target);
        Print("disk: target %u media changed, remounting\n", target);
    } else if (target == volume_active) {
        return fat_status();
    }
    volume_active = target;
    return fat_mount();
}

int32_t volume_boot(void)
{
    if (machine_adapter) {
        for (uint32_t i = 0; i < SCSI_DISKS; i++) {
            if (!scsi_capacity(i, &capacity[i])) {
                ready |= 1u << i;
            }
        }
    } else {
        ready = 1;
    }
    volume_root = (ready & 2u) ? 1u : 0u;
    volume_active = volume_root;
    return fat_mount();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
