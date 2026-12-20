/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "driver_request.h"

#include <string.h>

/* The one request entry of ADR 0076 (kernel ABI v17, Driver requests): a driver number selects a
 * table of operations, as a VxD's service table does. The same call serves privileged and
 * protected callers; the protected kernel sets driver_caller so that a request copies through the
 * caller's tables. */

static int32_t plain_copy_in(void *dst, uint32_t va, uint32_t bytes)
{
    memcpy(dst, (const void *)va, bytes);
    return 0;
}

static int32_t plain_copy_out(uint32_t va, const void *src, uint32_t bytes)
{
    memcpy((void *)va, src, bytes);
    return 0;
}

static bool plain_protected(void)
{
    return false;
}

DriverCaller driver_caller = { &plain_protected, &plain_copy_in, &plain_copy_out };

static const DriverTable *const drivers[] = {
    NULL, /* 0: no driver */
    &gfx_requests,
};

int32_t DriverRequest(uint32_t driver, uint32_t op, uint32_t a, uint32_t b, uint32_t c)
{
    const DriverTable *table = driver < sizeof drivers / sizeof drivers[0] ? drivers[driver] : NULL;

    if (table == NULL || op >= table->count || table->ops[op] == NULL) {
        return KERR_NO_SERVICE;
    }
    return table->ops[op](a, b, c);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
