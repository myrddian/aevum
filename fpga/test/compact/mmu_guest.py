#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build self-checking native guests for stack-v6-mmu."""
from pathlib import Path
from struct import pack, pack_into
import sys


def op(code, arg=0):
    return pack('<BB', code, arg)


def lit(value):
    return op(0xfe, 1) + pack('<I', value)


def store(addr, value):
    return lit(value) + lit(addr) + op(0x0d)


def guest(name, user, cause, address, pc, *, page=0xb, second=0xb, entry=0x80001000, ram=24):
    root, leaf, data, vector = 0x4000, 0x5000, 0x7480, 0x3000
    frame = (1 << ram) - 0x3000
    supervisor = bytearray()
    # All page table words are written through the real CPU write-back cache.
    for addr, value in [(root+0x800, leaf|1), (leaf+4, 0x8000|page), (leaf+8, 0xa000|second),
                        (leaf+12, frame|7), (leaf+16, frame|3), (leaf+20, (1 << ram)|7),
                        (leaf+24, 0xb00f), (leaf+28, 0), (root+0xf00, 0xf0000001),
                        (root+0xffc, leaf|1), (leaf+0xffc, 0x800b), (frame, 7)]:
        supervisor += store(addr, value)
    if name == 'mapped-device':
        supervisor += store(root+0xf00, leaf|1) + store(leaf+0x168, frame|7)
    if name == 'stack':
        supervisor += lit(0x80003f00) + op(0x3a, 1)
    supervisor += lit(data) + lit(vector) + op(0x3c)
    supervisor += lit(root) + op(0x3a, 24)
    ctrl = 0xffffffff if name == 'coherent' else 1
    supervisor += lit(ctrl) + op(0x3a, 29) + lit(entry) + op(0x3a, 25) + op(0)
    raw = bytearray(0xb000)
    raw[:len(supervisor)] = supervisor
    offset = entry & 4095
    raw[0x8000+offset:0x8000+offset+len(user)] = user
    raw[0xa000:0xb000] = raw[0x9000:0xa000]
    raw[0x9000:0xa000] = bytes(4096)
    pack_into('<6I', raw, data+52, 0x10000, 0x11000, 0x11000, 0x12000, 0x13000, 0x13000)
    # The physical trap handler checks the CPU-private record and protected data.
    handler = bytearray()
    for selector, expected in [(24, root), (25, cause), (26, address), (27, pc), (29, 1)]:
        handler += op(0x39, selector) + lit(expected) + op(0x0a)
    handler += lit(frame) + op(0x0c) + lit(42 if name in ("coherent", "mapped-device") else 7) + op(0x0a)
    handler += op(7) * 5 + lit(1) + op(7) + op(0)
    raw[vector:vector+len(handler)] = handler
    Path(name + '.c32n').write_bytes(b'C32N' + pack('<I', 7) + raw)


def disabled():
    # Trap 11 must be delivered by the supervisor before jumping to an untrusted PC.
    data, vector = 0x7480, 0x3000
    code = lit(data) + lit(vector) + op(0x3c)
    code += lit(1) + op(0x3a, 29) + lit(2) + op(0x3a, 29) + lit(0x80001000)
    pc = len(code)
    code += op(0x3a, 25) + op(0)
    raw = bytearray(0x8000)
    raw[:len(code)] = code
    pack_into('<6I', raw, data+52, 0x10000, 0x11000, 0x11000, 0x12000, 0x13000, 0x13000)
    handler = op(0x39, 29) + lit(0) + op(0x0a)
    for addr, value in [(data+4, 11), (data+8, pc)]:
        handler += lit(addr) + op(0x0c) + lit(value) + op(0x0a) + op(7)
    handler += lit(1) + op(7) + op(0)
    raw[vector:vector+len(handler)] = handler
    Path('disabled.c32n').write_bytes(b'C32N' + pack('<I', 7) + raw)


def build(ram):
    disabled()
    start, rw, ro = 0x80001000, 0x80003000, 0x80004000
    setup = store(rw, 42) + lit(ro) + op(0x0c) + op(3)
    guest('coherent', setup + store(ro, 99), 0x8b, ro, start+len(setup)+12, ram=ram)
    guest('mapped-device', store(0xf005a000, 42) + op(0), 0x96, start+14, start+14, ram=ram)
    guest('device', store(0xf005a004, 1), 0x8c, 0xf005a004, start+12, ram=ram)
    guest('ctrl-write', lit(0) + op(0x3a, 29), 0x96, start+6, start+6, ram=ram)
    guest('ctrl-read', op(0x39, 29), 0x96, start, start, ram=ram)
    guest('privilege', lit(0) + op(0x3a, 24), 0x96, start+6, start+6, ram=ram)
    guest('nx', op(0), 0x93, start, start, page=7, ram=ram)
    guest('tail', lit(42), 0x93, start+4096, start+4094, second=7, entry=start+4094, ram=ram)
    guest('split', lit(42) + op(0), 0x96, start+4100, start+4100, entry=start+4094, ram=ram)
    guest('byte', lit(ro+3) + op(0x18) + op(3) + lit(3) + lit(ro+1) + op(0x1a),
          0x8b, ro+1, start+22, ram=ram)
    guest('divide', lit(7) + lit(0) + op(0x22), 0x86, start+12, start+12, ram=ram)
    guest('illegal-vector', op(0x3c), 0x96, start, start, ram=ram)
    guest('stack', op(0x10, 1) + op(0) + op(0x11), 0x96, start+2, start+2, ram=ram)
    guest('return-stack', op(0x10, 1), 0x8a, (1 << ram)-4, start, ram=ram)
    guest('high', op(0), 0x96, 0xfffff000, 0xfffff000, entry=0xfffff000, ram=ram)
    for name, va, reason in [('zero', 0, 2), ('wx', rw+0x3000, 3), ('missing', rw+0x4000, 2),
                             ('frame', rw+0x2000, 4), ('directory', 0xf0001000, 4)]:
        guest(name, lit(va) + op(0x0c), 0x80 | reason, va, start+6, ram=ram)


if __name__ == '__main__':
    build(int(sys.argv[1]))
