#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build self-checking resumable-exit guests for stack-v6-mmu (ADR 0069)."""
from pathlib import Path
from struct import pack, pack_into
import sys

from mmu_guest import lit, op, store

HALT, DUP, DROP, SWAP, ADD, SUB, AND, XOR, EQ = 0, 2, 3, 4, 5, 6, 7, 9, 0x0a
LOAD, STORE, JMP, JZ, LOADB, STOREB, LOADH, STOREH = 0x0c, 0x0d, 0x0e, 0x0f, 0x18, 0x1a, 0x1b, 0x1d
MUL, GT, OVER, EI, RDCTX, WRCTX, SETTVEC, SYSCALL = 0x21, 0x29, 0x2b, 0x35, 0x39, 0x3a, 0x3c, 0x52
ROOT, LEAF, HANDLER, FRAME, CODE, STACK, SHADOW = 0x4000, 0x5000, 0x3000, 0x7000, 0x8000, 0x9000, 0xa000
OK, COUNT, TOP, SLOT = 0x7400, 0x7404, 0x7408, 0x740c
ENTRY, DEVICE, BAD = 0x80001000, 0x90000000, 0x04000000
# Distinct user stack registers, restored by RESUME and recorded again at the final exit.
USER = [(2, 28, 0x80003100), (3, 32, 0x80003700), (0, 16, 0x80003600), (4, 36, 0x80003800),
        (5, 40, 0x80003f00), (1, 20, 0x80003e00), (6, 24, 0x80003d00)]


class Asm:
    """Native code at a fixed base with absolute long-form references to labels."""

    def __init__(self, base):
        self.base, self.code, self.labels, self.fixups = base, bytearray(), {}, []

    def at(self):
        return self.base + len(self.code)

    def mark(self, name):
        self.labels[name] = self.at()
        return self

    def i(self, *codes):
        for code in codes:
            self.code += op(code)
        return self

    def arg(self, code, value):
        self.code += op(code, value)
        return self

    def lit(self, value):
        self.code += lit(value & 0xffffffff)
        return self

    def ref(self, code, name):
        self.fixups.append((len(self.code) + 2, name))
        self.code += op(0xfe, code) + bytes(4)
        return self

    def expect(self, addr, value):
        """AND the accumulated flag with mem[addr] == value."""
        return self.lit(addr).i(LOAD).lit(value).i(EQ, AND)

    def expect_ctx(self, selector, value):
        return self.arg(RDCTX, selector).lit(value).i(EQ, AND)

    def resume(self):
        return self.lit(FRAME).arg(WRCTX, 30)

    def finish(self, halt, operand=1, extra=(), user=USER):
        """Check the final privileged exit at user label halt and halt with the flag."""
        self.lit(1).expect_ctx(25, 0x96).expect(FRAME + 4, 12).expect(FRAME + 8, halt)
        self.expect(FRAME + 80, 1).expect(FRAME + 84, operand).expect(FRAME + 44, 1)
        for _, offset, value in user:
            self.expect(FRAME + offset, value)
        self.expect(OK, 1)
        for addr, value in extra:
            self.expect(addr, value)
        return self.i(HALT)

    def link(self):
        for pos, name in self.fixups:
            pack_into('<I', self.code, pos, self.labels[name])
        return bytes(self.code)


def boot(setup=b''):
    """Map user text and stack pages, install the frame and enter user mode with IE set."""
    code = bytearray()
    for addr, value in [(ROOT + 0x800, LEAF | 1), (LEAF + 4, CODE | 0xb), (LEAF + 12, STACK | 7)]:
        code += store(addr, value)
    code += lit(FRAME) + lit(HANDLER) + op(SETTVEC) + lit(ROOT) + op(WRCTX, 24)
    code += lit(1) + op(WRCTX, 29)
    for selector, _, value in USER:
        code += lit(value) + op(WRCTX, selector)
    return bytes(code) + setup + op(EI) + lit(ENTRY) + op(WRCTX, 25) + op(HALT)


def image(name, supervisor, user, handler, data=b''):
    raw = bytearray(0xb000) + data  # data fills physical memory from 0xb000
    raw[:len(supervisor)] = supervisor
    assert len(user) <= STACK - CODE, f"{name}: user code past its page"
    raw[CODE:CODE + len(user)] = user
    raw[HANDLER:HANDLER + len(handler)] = handler
    # Recovery stacks at offsets 52-72, then the scratch flag the handlers accumulate.
    pack_into('<6I', raw, FRAME + 52, 0x10000, 0x11000, 0x11000, 0x12000, 0x13000, 0x13000)
    pack_into('<I', raw, OK, 1)
    Path(name + '.c32n').write_bytes(b'C32N' + pack('<I', 7) + raw)


def syscall(depth):
    """SYSCALL at a live depth. The service checks every saved word and changes the top."""
    user = Asm(ENTRY)
    for value in range(1, depth + 1):
        user.arg(1, value)
    user.mark('call').i(SYSCALL)
    if depth == 0:
        user.lit(0x5a).i(EQ)
    elif depth == 1:
        user.lit(101).i(EQ)
    else:
        user.i(XOR).lit((depth - 1) ^ (depth + 100)).i(EQ)
        for value in range(depth - 2, 0, -1):
            user.i(SWAP).arg(1, value).i(EQ, AND)
    user.mark('halt').i(HALT)
    call = user.labels['call']
    kernel = Asm(HANDLER)
    kernel.lit(FRAME + 4).i(LOAD).lit(16).i(EQ).ref(JZ, 'final')
    kernel.lit(1).expect(FRAME + 80, depth)
    for index in range(depth):
        kernel.expect(FRAME + 84 + 4 * index, index + 1)
    kernel.expect(FRAME + 8, call + 2).expect(FRAME + 12, call + 2).expect(FRAME + 44, 1)
    kernel.expect_ctx(25, 0x86).expect_ctx(27, call).lit(OK).i(STORE)
    if depth == 0:
        kernel.lit(1).lit(FRAME + 80).i(STORE).lit(0x5a).lit(FRAME + 84).i(STORE)
    else:
        top = FRAME + 80 + 4 * depth
        kernel.lit(top).i(LOAD).lit(100).i(ADD).lit(top).i(STORE)
    kernel.resume().mark('final').finish(user.labels['halt'])
    image(f'syscall-{depth}', boot(), user.link(), kernel.link())


def accumulate(steps):
    acc = 0
    for value in range(steps, 0, -1):
        acc = (acc * 5 + value) & 0xffffffff
    return acc


def interrupt():
    """Two timer interrupts preempt a user loop. The result must match an uninterrupted run."""
    steps, consts = 400, range(3, 33, 3)
    user = Asm(ENTRY)
    for value in consts:
        user.arg(1, value)
    user.lit(0).lit(steps).mark('loop')
    user.i(SWAP).arg(1, 5).i(MUL, OVER, ADD, SWAP).arg(1, 1).i(SUB, DUP)
    user.ref(JZ, 'done').ref(JMP, 'loop')
    user.mark('done').i(DROP).lit(accumulate(steps)).i(EQ)
    for value in reversed(consts):
        user.i(SWAP).arg(1, value).i(EQ, AND)
    user.mark('halt').i(HALT)
    kernel = Asm(HANDLER)
    kernel.arg(RDCTX, 25).lit(0x97).i(EQ).ref(JZ, 'final')
    kernel.lit(OK).i(LOAD).expect(FRAME + 4, 12).expect(FRAME + 44, 1)
    # The interrupted file holds the constants under acc, i and any loop temporaries.
    kernel.lit(FRAME + 80).i(LOAD).arg(1, 11).i(GT, AND)
    for index, value in enumerate(consts):
        kernel.expect(FRAME + 84 + 4 * index, value)
    kernel.lit(OK).i(STORE)
    kernel.lit(0).lit(0xf0052008).i(STORE).lit(1).lit(0xf005a008).i(STORE)
    kernel.lit(COUNT).i(LOAD).arg(1, 1).i(ADD, DUP).lit(COUNT).i(STORE).arg(1, 2).i(EQ).ref(JZ, 'resume')
    kernel.lit(0).lit(0xf0052000).i(STORE).mark('resume').resume()
    kernel.mark('final').finish(user.labels['halt'], extra=[(COUNT, 2)])
    setup = lit(1500) + lit(0xf0052000) + op(STORE) + lit(1) + lit(0xf005a004) + op(STORE)
    image('interrupt', boot(setup), user.link(), kernel.link())


def emulate(kernel, codes, body):
    """Dispatch on the trapped opcode, then AND the MMU status check into OK and resume."""
    for code in codes:
        kernel.i(DUP).lit(code).i(EQ).ref(JZ, f'not{code:x}').i(DROP)
        body(kernel, code)
        kernel.ref(JMP, 'emulated').mark(f'not{code:x}')


def emulated():
    """Byte, halfword and word accesses to an unmapped page, emulated on shadow RAM."""
    user = Asm(ENTRY)
    user.lit(0x11223344).lit(DEVICE).i(STORE)
    user.lit(0x1ab).lit(DEVICE + 5).i(STOREB).lit(0x1beef).lit(DEVICE + 10).i(STOREH)
    user.lit(DEVICE).i(LOAD).lit(0x11223344).i(EQ)
    for addr, code, value in [(5, LOADB, 0xab), (10, LOADH, 0xbeef), (4, LOAD, 0xab00),
                              (8, LOAD, 0xbeef0000), (6, LOADB, 0)]:
        user.lit(DEVICE + addr).i(code).lit(value).i(EQ, AND)
    user.mark('halt').i(HALT)
    kernel = Asm(HANDLER)
    kernel.arg(RDCTX, 25).lit(0x96).i(EQ).ref(JZ, 'emulate')
    shadow = [(SHADOW, 0x11223344), (SHADOW + 4, 0xab00), (SHADOW + 8, 0xbeef0000), (SHADOW + 12, 0)]
    kernel.finish(user.labels['halt'], extra=[(COUNT, 9)] + shadow)
    # TOP holds the frame address of the saved TOS and SLOT the shadow word for its address.
    kernel.mark('emulate').lit(FRAME + 80).i(LOAD).arg(1, 4).i(MUL).lit(FRAME + 80).i(ADD)
    kernel.lit(TOP).i(STORE).lit(TOP).i(LOAD, LOAD).lit(0xfff).i(AND).lit(SHADOW).i(ADD)
    kernel.lit(SLOT).i(STORE).lit(FRAME + 8).i(LOAD).lit(CODE - ENTRY).i(ADD, LOADB)

    def store_value(asm, code):
        asm.lit(TOP).i(LOAD).arg(1, 4).i(SUB, LOAD).lit(SLOT).i(LOAD, code)
        asm.lit(FRAME + 80).i(LOAD).arg(1, 2).i(SUB).lit(FRAME + 80).i(STORE)
        asm.arg(RDCTX, 25).lit(0x8a).i(EQ)

    def load_value(asm, code):
        asm.lit(SLOT).i(LOAD, code).lit(TOP).i(LOAD, STORE).arg(RDCTX, 25).lit(0x82).i(EQ)

    emulate(kernel, [STORE, STOREB, STOREH], store_value)
    emulate(kernel, [LOAD, LOADB, LOADH], load_value)
    kernel.i(HALT).mark('emulated').lit(OK).i(LOAD, AND).lit(OK).i(STORE)
    # Continue after the emulated access.
    kernel.lit(FRAME + 12).i(LOAD).lit(FRAME + 8).i(STORE)
    kernel.lit(COUNT).i(LOAD).arg(1, 1).i(ADD).lit(COUNT).i(STORE).resume()
    image('emulated', boot(), user.link(), kernel.link())


def stops():
    """A fault while RESUME reads its frame, and a fault while the frame is busy."""
    user = Asm(ENTRY).i(SYSCALL, HALT).link()
    image('stop-resume', boot(), user, Asm(HANDLER).lit(BAD).arg(WRCTX, 30).i(HALT).link())
    image('stop-nested', boot(), user, Asm(HANDLER).lit(BAD).i(LOAD, HALT).link())


def supervisor():
    """SYSCALL in supervisor mode delivers reason 11 at its own address."""
    code = Asm(0).lit(FRAME).lit(HANDLER).i(SETTVEC).mark('call').i(SYSCALL, HALT)
    kernel = Asm(HANDLER).lit(1).expect(FRAME, 1).expect(FRAME + 4, 11)
    kernel.expect(FRAME + 8, code.labels['call']).expect(FRAME + 80, 0).i(HALT)
    image('supervisor-syscall', code.link(), b'', kernel.link())


def null():
    """Four null system calls, timed by the test bench between user entries."""
    user = Asm(ENTRY).i(SYSCALL, SYSCALL, SYSCALL, SYSCALL).arg(1, 1).mark('halt').i(HALT)
    kernel = Asm(HANDLER).lit(FRAME + 4).i(LOAD).lit(16).i(EQ).ref(JZ, 'final').resume()
    kernel.mark('final').finish(user.labels['halt'])
    image('null', boot(), user.link(), kernel.link())


if __name__ == '__main__':
    for live in (0, 1, 63, 64):
        syscall(live)
    interrupt()
    emulated()
    stops()
    supervisor()
    null()
