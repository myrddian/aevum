/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "fs.h"
#include "scsi.h"

#include <string.h>

/* DirList's text (spec/abi/kernel-v1.md#files-and-directories): one line for each live entry but
 * . and .. and those with a damaged name, in directory order, with the name as stored and a / after
 * a directory's. */

/* The listing being written by dir_list. */
typedef struct Listing {
    uint8_t *buf;
    uint32_t max;
    uint32_t length;
    int32_t count;
    bool root;
} Listing;

static int32_t visit_list(const uint8_t *raw, void *context)
{
    Listing *listing = context;
    char text[NAME_BYTES + 4];
    DirEntry entry;
    uint32_t length;

    if (!dir_listed(raw)) {
        return 0;
    }
    entry_decode(raw, &entry);
    if (listing->root && volume_target(entry.name) != volume_root) {
        return 0;
    }
    length = path_entry_text(&entry, text);
    text[length++] = '\n';
    if (listing->max - listing->length <= length) {
        return KERR_NO_SPACE;
    }
    memcpy(listing->buf + listing->length, text, length);
    listing->length += length;
    listing->count++;
    return 0;
}

/* Writes a line for each entry that dir_listed takes, in directory order, and a NUL. Returns the
 * count, or -3 when the lines and the NUL do not fit in max bytes. */
int32_t dir_list(uint32_t dir, uint8_t *buf, uint32_t max)
{
    Listing listing;
    DirSlot slot;
    int32_t result;

    if (max == 0) {
        return KERR_NO_SPACE;
    }
    listing.buf = buf;
    listing.max = max;
    listing.length = 0;
    listing.count = 0;
    listing.root = dir == ROOT_DIR && volume_active == volume_root;
    result = dir_scan(dir, &visit_list, &listing, &slot);
    if (listing.root && !result) {
        for (uint32_t i = 0; i < SCSI_DISKS; i++) {
            const char *mount = volume_name(i);
            if (mount) {
                uint32_t length = strlen(mount);
                if (max - listing.length <= length + 2u) {
                    result = KERR_NO_SPACE;
                    break;
                }
                memcpy(buf + listing.length, mount, length);
                listing.length += length;
                buf[listing.length++] = '/';
                buf[listing.length++] = '\n';
                listing.count++;
            }
        }
    }
    buf[listing.length] = 0;
    return result < 0 ? result : listing.count;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
