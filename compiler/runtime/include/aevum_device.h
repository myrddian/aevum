/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_DEVICE_H
#define AEVUM_DEVICE_H

#include <stdint.h>

typedef int32_t AevumDeviceStatus;

#define AEVUM_DEVICE_OK 0
#define AEVUM_DEVICE_PENDING 1

/* Match the kernel results that device libraries can forward. */
#define AEVUM_DEVICE_NO_SPACE (-3)
#define AEVUM_DEVICE_INVALID (-4)
#define AEVUM_DEVICE_IO (-5)
#define AEVUM_DEVICE_BUSY (-6)

#define AEVUM_DEVICE_CONFLICT (-32)
#define AEVUM_DEVICE_REFUSED (-33)
#define AEVUM_DEVICE_FAULT_UNAVAILABLE (-34)
/* The graphics epoch changed and the library could not restore the session. */
#define AEVUM_DEVICE_LOST (-35)

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
