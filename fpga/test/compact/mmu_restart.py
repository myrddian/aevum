#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build guests where a multiword instruction faults on an unmapped page (ADR 0073).

The handler maps the page and resumes at PC. Each guest must end exactly as an
uninterrupted run would, after exactly one repaired fault."""
from mmu_guest import lit, op, store
from mmu_resume import (Asm, boot, image, COUNT, EQ, FRAME, HALT, HANDLER, LEAF, OK, RDCTX, ROOT,
                        JZ, STORE, SWAP, AND, ADD, LOAD, SYSCALL, USER, WRCTX, XOR)

SAVE, RESTORE = 0x3b, 0x50
# The data stack spans user pages 4 and 5 at 80004000, above any installed RAM, so these guests
# also check that user addresses are not bounded by the RAM size. Physical pages lie past the
# image.
LOW, HIGH = (LEAF + 16, 0xb000 | 7), (LEAF + 20, 0xc000 | 7)
DSP, DS_LIMIT, DS_BASE = 0x80005080, 0x80004c00, 0x80005100
STACKS = [(sel, offset, {0: DSP, 2: DS_LIMIT, 3: DS_BASE}.get(sel, value)) for sel, offset, value in USER]
STORE_FAULT, LOAD_FAULT = 0x8a, 0x82


def setup(*pages):
    """Point the data stack across both pages and map the given pages."""
    code = b''
    for selector, value in ((3, DS_BASE), (2, DS_LIMIT), (0, DSP)):
        code += lit(value) + op(WRCTX, selector)
    for addr, value in pages:
        code += store(addr, value)
    return code


def check(user, depth):
    """With 1..depth live and depth on top, leave one flag: every word is in place."""
    user.i(XOR).lit((depth - 1) ^ depth).i(EQ)
    for value in range(depth - 2, 0, -1):
        user.i(SWAP).arg(1, value).i(EQ, AND)
    return user.mark('halt').i(HALT)


def handler(user, status):
    """Map both stack pages on the one expected fault. A SYSCALL unmaps the high page.
    Any other exit halts with zero at once."""
    kernel = Asm(HANDLER)
    kernel.arg(RDCTX, 25).lit(0x96).i(EQ).ref(JZ, 'exit')
    kernel.finish(user.labels['halt'], extra=[(COUNT, 1)], user=STACKS)
    kernel.mark('exit').lit(FRAME + 4).i(LOAD).lit(16).i(EQ).ref(JZ, 'fault')
    kernel.lit(0).lit(HIGH[0]).i(STORE).lit(ROOT).arg(WRCTX, 24).resume()
    kernel.mark('fault').arg(RDCTX, 25).lit(status).i(EQ).ref(JZ, 'stop')
    for addr, value in (LOW, HIGH):
        kernel.lit(value).lit(addr).i(STORE)
    kernel.lit(ROOT).arg(WRCTX, 24)
    kernel.lit(COUNT).i(LOAD).arg(1, 1).i(ADD).lit(COUNT).i(STORE).resume()
    kernel.mark('stop').lit(0).i(HALT)
    return kernel.link()


def save(name, mapped):
    """SAVE 64 words across both pages with one page unmapped, then RESTORE them."""
    user = Asm(0x80001000)
    for value in range(1, 65):
        user.arg(1, value)
    check(user.i(SAVE, RESTORE), 64)
    image(name, boot(setup(mapped)), user.link(), handler(user, STORE_FAULT))


def restore():
    """RESTORE 63 words and a result word when the frame's top page was unmapped after SAVE."""
    user = Asm(0x80001000)
    for value in range(1, 64):
        user.arg(1, value)
    user.i(SAVE, SYSCALL).arg(1, 0x77).i(RESTORE)
    user.i(XOR).lit(63 ^ 0x77).i(EQ)
    for value in range(62, 0, -1):
        user.i(SWAP).arg(1, value).i(EQ, AND)
    user.mark('halt').i(HALT)
    image('restart-restore', boot(setup(LOW, HIGH)), user.link(), handler(user, LOAD_FAULT))


if __name__ == '__main__':
    save('restart-save-low', HIGH)
    save('restart-save-high', LOW)
    restore()
