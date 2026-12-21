/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* Privileged instructions a protected program's libraries use for themselves, emulated so that
 * code written for a privileged task runs unchanged (ADR 0076, Guards in protected mode):
 *
 * - DI and EI do nothing. Each trapped access checks the task's claim.
 *   ProgramLock serializes sibling heap operations. Interrupts stay on in user mode.
 * - RDCTX 7 pushes the user's IE from the frame, 1, so a library that sleeps only with
 *   interrupts on sleeps. RDCTX 2 and 3 push the data stack's limit and base from the frame.
 *
 * Every other privileged instruction, and RDCTX of any other register, ends the program. */

#define OP_EI 0x35u
#define OP_DI 0x36u
#define OP_RDCTX 0x39u
#define OP_LONG 0xFEu /* a long instruction: FE, the opcode, then a 32-bit operand */
#define CTX_DS_LIMIT 2u
#define CTX_DS_BASE 3u
#define CTX_IE 7u
#define OPERAND_MAX 64u

/* The byte at va in process's executable user pages, or false when it is not one. Instructions
 * are packed (native v6), so an instruction's bytes are read one at a time and may cross a page. */
static bool code_byte(const PProcess *process, uint32_t va, uint32_t *byte)
{
    uint32_t pa = protected_translate(process, va, PTE_V | PTE_U | PTE_X);

    if (pa == 0) {
        return false;
    }
    *byte = *(const uint8_t *)pa;
    return true;
}

/* The context selector of the RDCTX at pc, short (39 u) or long (FE 39 and a 32-bit operand). */
static bool rdctx_selector(const PProcess *process, uint32_t pc, uint32_t *selector)
{
    uint32_t first;
    uint32_t second;
    uint32_t byte;
    uint32_t i;

    if (!code_byte(process, pc, &first) || !code_byte(process, pc + 1u, &second)) {
        return false;
    }
    if (first == OP_RDCTX) {
        *selector = second;
        return true;
    }
    if (first != OP_LONG || second != OP_RDCTX) {
        return false;
    }
    *selector = 0;
    for (i = 0; i < 4u; i++) {
        if (!code_byte(process, pc + 2u + i, &byte)) {
            return false;
        }
        *selector |= byte << (8u * i);
    }
    return true;
}

static bool context(const uint32_t *frame, uint32_t code, uint32_t *value)
{
    switch (code) {
    case CTX_DS_LIMIT:
        *value = frame[PFRAME_DS_LIMIT];
        return true;
    case CTX_DS_BASE:
        *value = frame[PFRAME_DS_BASE];
        return true;
    case 8u:
    case 9u:
    case 10u:
        *value = protected_current()->pairs[code - 8u];
        return true;
    case CTX_IE:
        *value = frame[PFRAME_IE] & 1u;
        return true;
    default:
        return false;
    }
}

/* Emulates process's last exit and returns true when it was one of the instructions above,
 * leaving the frame to resume after it; returns false, changing nothing, otherwise. */
bool protected_instruction(PProcess *process)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t pc = frame[PFRAME_PC];
    uint32_t opcode;
    uint32_t extension;
    uint32_t value;

    if ((process->status & MMU_STATUS_KIND) != MMU_KIND_TRAP || frame[PFRAME_REASON] == TRAP_SYSCALL ||
        !code_byte(process, pc, &opcode) || !code_byte(process, pc + 1u, &extension)) {
        return false;
    }
    if ((opcode == OP_DI || opcode == OP_EI) && extension == 0) {
        /* nothing to do: see above */
    } else if (opcode == OP_RDCTX && extension == 18u && count < OPERAND_MAX && pc == process->reply_pc) {
        /* The device driver accepted the preceding word. Never sample
         * a supervisor bus reply. */
        frame[PFRAME_OPERANDS + count] = 0;
        frame[PFRAME_COUNT] = count + 1u;
        process->reply_pc = 0;
    } else if (rdctx_selector(process, pc, &value) && count < OPERAND_MAX && context(frame, value, &value)) {
        frame[PFRAME_OPERANDS + count] = value;
        frame[PFRAME_COUNT] = count + 1u;
    } else {
        return false;
    }
    /* A privilege trap leaves PC and NPC both at the instruction, so resume after it, as a SYSCALL
     * does: two bytes, or six for a long form. */
    pc += opcode == OP_LONG ? 6u : 2u;
    frame[PFRAME_PC] = pc;
    frame[PFRAME_NPC] = pc;
    protected_stats.instructions++;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
