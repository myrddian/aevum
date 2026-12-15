// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
#ifndef CONS32_DSP_H
#define CONS32_DSP_H

#include <cons32.h>

/* These words exist only after the kernel's compact sound probe succeeds. */
#define CONS32_DSP_REG(n) ((__device uint32_t *)(0xf005b600u + (n)))
#define CONS32_DSP_ID        CONS32_DSP_REG(0x00u)
#define CONS32_DSP_COMMAND   CONS32_DSP_REG(0x04u)
#define CONS32_DSP_STATUS    CONS32_DSP_REG(0x08u)
#define CONS32_DSP_GENERATION CONS32_DSP_REG(0x0cu)
#define CONS32_DSP_SHAPE     CONS32_DSP_REG(0x10u)
#define CONS32_DSP_IMAGE     CONS32_DSP_REG(0x14u)
#define CONS32_DSP_PARAM     CONS32_DSP_REG(0x18u)
#define CONS32_DSP_COUNTS    CONS32_DSP_REG(0x1cu)
#define CONS32_DSP_COST      CONS32_DSP_REG(0x20u)
#define CONS32_DSP_FAULT     CONS32_DSP_REG(0x24u)
#define CONS32_DSP_FRAME     CONS32_DSP_REG(0x28u)
#define CONS32_DSP_PATCH     CONS32_DSP_REG(0x2cu)

#define DSP_STOP 1u
#define DSP_BEGIN 2u
#define DSP_COMMIT 3u
#define DSP_RUN 4u
#define DSP_APPLY 5u
#define DSP_QUIET 6u
#define DSP_RESTORE 7u
#define DSP_DROP 8u

#define DSP_FACTORY 0u
#define DSP_STOPPED 1u
#define DSP_LOADING 2u
#define DSP_PRIMING 3u
#define DSP_RUNNING 4u
#define DSP_FAULTED 5u
#define DSP_STATE 7u
#define DSP_VALID 8u
#define DSP_PENDING 16u

#endif
