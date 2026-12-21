#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build a guest that re-enters user mode through the trap handler (ADR 0069).

Five user residencies share one code page and one data frame. The bench prints the
page-table reads of each residency. test.sh expects WALKS below: a trap and ENTER keep
both TLBs, while ROOT, FLUSH and a cleared ENABLE each force a refill.
"""
from pathlib import Path
from struct import pack, pack_into
import sys

from mmu_guest import lit, op, store

WALKS = '6 0 4 4 4'
ROOT, LEAF, DATA, VECTOR, COUNTER, EXPECTED = 0x4000, 0x5000, 0x7480, 0x3000, 0x7400, 0x7300
START, RW, RO = 0x80001000, 0x80003000, 0x80004000
LOAD, STORE, ADD, SUB, EQ, DUP, DROP, HALT = 0x0c, 0x0d, 0x05, 0x06, 0x0a, 0x02, 0x03, 0x00
RDCTX, WRCTX = 0x39, 0x3a


def assemble(items, base):
    """Join byte strings, labels and long JZ instructions to absolute labels."""
    labels, offset = {}, base
    for item in items:
        if isinstance(item, str):
            labels[item] = offset
        else:
            offset += 6 if isinstance(item, tuple) else len(item)
    code = bytearray()
    for item in items:
        if isinstance(item, tuple):
            code += op(0xfe, 0x0f) + pack('<I', labels[item[1]])
        elif not isinstance(item, str):
            code += item
    return bytes(code)


def user():
    """Return the three user entry points' code, placed in the page at START."""
    first = lit(RW) + op(LOAD) + op(DROP) + lit(RO) + op(LOAD) + op(DROP)
    first += store(RW, 42) + op(HALT)
    # Hits only: increment the shared frame, then write the read-only alias.
    second = lit(RW) + op(LOAD) + lit(1) + op(ADD) + lit(RW) + op(STORE) + store(RO, 7)
    refill = lit(RW) + op(LOAD) + op(DROP) + op(HALT)
    return {0: first, 0x100: second, 0x200: refill}


def handler(frame):
    """Check each trap's status, then re-enter after keeping or discarding translations."""
    def enter(offset, *controls):
        code = op(DROP)
        for selector, value in controls:
            code += lit(value) + op(WRCTX, selector)
        return code + lit(START + offset) + op(WRCTX, 25)

    count = lit(COUNTER) + op(LOAD) + op(DUP) + lit(1) + op(ADD) + lit(COUNTER) + op(STORE)
    status = op(DUP) + op(DUP) + op(ADD) + op(DUP) + op(ADD) + lit(EXPECTED) + op(ADD) + op(LOAD)
    status += op(RDCTX, 25) + op(EQ)
    step = lit(1) + op(SUB) + op(DUP)
    return assemble([
        count, store(DATA, 0), status, ('jz', 'fail'),
        op(DUP), ('jz', 'kept'), step, ('jz', 'root'), step, ('jz', 'flush'),
        step, ('jz', 'disable'), op(DROP),
        lit(frame) + op(LOAD) + lit(43) + op(EQ) + op(HALT),
        'fail', lit(0) + op(HALT),
        'kept', enter(0x100, (29, 1)),
        'root', enter(0x200, (24, ROOT)),
        'flush', enter(0x200, (29, 3)),
        'disable', enter(0x200, (29, 0), (29, 1)),
    ], VECTOR)


def build(ram):
    frame = (1 << ram) - 0x3000
    supervisor = bytearray()
    for addr, value in [(ROOT+0x800, LEAF|1), (LEAF+4, 0x8000|0xb), (LEAF+12, frame|7),
                        (LEAF+16, frame|3), (frame, 0), (COUNTER, 0)]:
        supervisor += store(addr, value)
    supervisor += lit(DATA) + lit(VECTOR) + op(0x3c)
    supervisor += lit(ROOT) + op(WRCTX, 24) + lit(1) + op(WRCTX, 29) + lit(START) + op(WRCTX, 25)
    supervisor += op(HALT)
    raw = bytearray(0x9000)
    raw[:len(supervisor)] = supervisor
    code = handler(frame)
    raw[VECTOR:VECTOR+len(code)] = code
    for offset, text in user().items():
        raw[0x8000+offset:0x8000+offset+len(text)] = text
    pack_into('<5I', raw, EXPECTED, 0x96, 0x8b, 0x96, 0x96, 0x96)
    pack_into('<6I', raw, DATA+52, 0x10000, 0x11000, 0x11000, 0x12000, 0x13000, 0x13000)
    Path('retain.c32n').write_bytes(b'C32N' + pack('<I', 7) + raw)


if __name__ == '__main__':
    if sys.argv[1:] == ['--walks']:
        print(WALKS)
    else:
        build(int(sys.argv[1]))
