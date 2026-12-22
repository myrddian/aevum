// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
#ifndef AEVUM_DSP_H
#define AEVUM_DSP_H

#include <aevum.h>

/* These words exist only after the kernel's compact sound probe succeeds. */
#define AEVUM_DSP_REG(n) ((__device uint32_t *)(0xf005b600u + (n)))
#define AEVUM_DSP_ID        AEVUM_DSP_REG(0x00u)
#define AEVUM_DSP_COMMAND   AEVUM_DSP_REG(0x04u)
#define AEVUM_DSP_STATUS    AEVUM_DSP_REG(0x08u)
#define AEVUM_DSP_GENERATION AEVUM_DSP_REG(0x0cu)
#define AEVUM_DSP_SHAPE     AEVUM_DSP_REG(0x10u)
#define AEVUM_DSP_IMAGE     AEVUM_DSP_REG(0x14u)
#define AEVUM_DSP_PARAM     AEVUM_DSP_REG(0x18u)
#define AEVUM_DSP_COUNTS    AEVUM_DSP_REG(0x1cu)
#define AEVUM_DSP_COST      AEVUM_DSP_REG(0x20u)
#define AEVUM_DSP_FAULT     AEVUM_DSP_REG(0x24u)
#define AEVUM_DSP_FRAME     AEVUM_DSP_REG(0x28u)
#define AEVUM_DSP_PATCH     AEVUM_DSP_REG(0x2cu)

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
