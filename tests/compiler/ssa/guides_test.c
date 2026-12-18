/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "value_guides.h"

#include <stdio.h>
#include <string.h>

/* The private v7 file must fit without automatic spilling. */
static int failures;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond);   \
            failures++;                                                                \
        }                                                                              \
    } while (0)

static void charge_values(void)
{
    CHECK(guide_depth_charge(0, 40, 3) == 0);
    CHECK(guide_depth_charge(0, 61, 3) == 0);
    CHECK(guide_depth_charge(0, 61, 4) > 0);
    CHECK(guide_depth_charge(0, 61, 5) == guide_depth_charge(0, 61, 4));
    CHECK(guide_depth_charge(10, 51, 4) > 0);
    CHECK(guide_depth_charge(VALUE_ENTRY_DEPTH, 10, 1) == 0);
}

static void memory_prices(void)
{
    static const Op ops[] = {OP_LDL, OP_LOAD, OP_LOADB, OP_LOADBS, OP_LOADH, OP_LOADHS,
                             OP_STL, OP_STORE, OP_STOREB, OP_STOREH};
    Insn in = {0};
    int i;

    for (i = 0; i < (int)(sizeof ops / sizeof ops[0]); i++) {
        in.op = ops[i];
        CHECK(guide_clocks(&in) == 20);
    }
    in.op = OP_PICK;
    CHECK(guide_clocks(&in) == 1);
}

/* The first copy of this repeated load is worth keeping only if it fits. */
static int held_at(int peak)
{
    Image im;
    StackFunction f;
    ValuePlan plan;
    ValueUse use;
    ValueGroup group;
    ValueSource source;
    int depth[5] = {0, 0, 1, 1, 1};
    uint32_t loop[5] = {1, 1, 1, 4, 4};
    int held;

    image_init(&im);
    emit_op(&im, OP_NOP);
    emit_imm(&im, OP_LIT, 1000);
    emit_op(&im, OP_LOAD);
    emit_imm(&im, OP_LIT, 1000);
    emit_op(&im, OP_LOAD);
    memset(&f, 0, sizeof f);
    f.image = &im;
    f.begin = 0;
    f.end = im.count;
    f.depth = depth;
    f.loop = loop;
    f.peak = peak;
    f.locals = 1;
    memset(&group, 0, sizeof group);
    group.source = 2;
    group.sources = 1;
    group.last = -1;
    group.parent = -1;
    source.at = 2;
    source.group = 0;
    use.start = 3;
    use.end = 4;
    use.group = 0;
    use.live = 1;
    plan.uses = &use;
    plan.use_count = 1;
    plan.groups = &group;
    plan.group_count = 1;
    plan.sources = &source;
    plan.source_count = 1;
    held = value_plan(&f, &plan, 12) == 1 && group.temp == 0;
    image_free(&im);
    return held;
}

static void plan_charges(void)
{
    CHECK(held_at(10));
    CHECK(held_at(61 - VALUE_ENTRY_DEPTH));
    CHECK(held_at(62 - VALUE_ENTRY_DEPTH)); /* just fits the buffer */
    CHECK(!held_at(63 - VALUE_ENTRY_DEPTH));
}

int guides_test(void)
{
    charge_values();
    memory_prices();
    plan_charges();
    return failures;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
