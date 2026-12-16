# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Small hardware fixture for depth 63 and CTX 20, beyond the v6 assembler."""

import struct
import sys

HALT = 6 << 60
ZERO, ONE, FOUR, TOS, RPOP, CTX = 16, 17, 18, 19, 26, 30
words = [HALT] * 4096
pc = 0


def emit(op=0, a=0, m=ZERO, left=0, *, reg=None, dst=None, stack=0, mem=0, pos=0):
    global pc
    assert dst is None or reg is None
    kind = 2 if dst is not None else 1 if reg is not None else 0
    words[pc] = (op << 41 | left << 39 | a << 31 | m << 26 | kind << 24 |
                 (dst or reg or 0) << 16 | stack << 14 | mem << 11 | pos << 5)
    pc += 1


def jump(addr):
    return 1 << 60 | addr << 45


words[0] = jump(8)
words[1] = jump(1)  # Underflow parks here.
pc = 8
emit(13, m=ONE, pos=12, reg=1)
emit(a=1, dst=19)  # DSP at 0x1000, explicitly maintained.
emit(13, m=ONE, pos=13, reg=5)
emit(a=5, dst=25)
emit(a=5, dst=20)
emit(1, m=ONE, dst=16, stack=1)
for _ in range(63):
    emit(1, m=FOUR, dst=16, stack=1)
emit(a=63, left=3, dst=16, stack=1)  # PICK 63 at capacity must vector.
pc += 1  # Fallthrough would HALT.
words[2] = jump(pc)
emit(1, a=20, m=CTX, reg=5)
emit(a=63, left=3, dst=31)  # XCH 63 moves the oldest word to TOS.
emit(a=1, m=TOS, mem=2)  # Ordinary RAM alias, no implicit writes.
emit(a=1, reg=2, mem=1)
emit(1, a=20, m=CTX, reg=10)
emit(a=1, m=TOS, stack=2, mem=2)  # Explicit save with POP.
emit(a=1, dst=16, stack=1, mem=1)  # Explicit restore with PUSH.
emit(left=1, reg=3)
emit(a=63, left=1, dst=30, stack=2)  # PUT 63
emit(a=62, left=3, reg=4)
emit(7, dst=0)
emit(13, m=ONE, pos=15, reg=1)
emit(13, a=1, m=ONE, pos=16, reg=1)
emit(11, a=1, m=0, reg=6)
emit(14, a=1, m=0, reg=7)
emit(15, a=1, m=0, reg=8)
emit(1, m=FOUR, dst=21)
emit(11, a=1, m=RPOP, reg=9)
emit(a=63, left=3, reg=11)  # At depth 63 there is no index 63.

dispatch = [4096] * 1024

if "--native" in sys.argv:
    # Execute real short and wide native instructions through the production
    # fetch unit. Leave the old far-dispatch slots empty deliberately.
    words[0] = jump(128)
    words[2] = (4 << 60) | (ZERO << 26)  # NATIVE after expected overflow.
    pc = 128
    code = bytes.fromhex("49 3f 2d 3f 4a 3f 2d 3e fe 2d ff ff ff ff 00 00")
    for offset in range(0, len(code), 4):
        data = int.from_bytes(code[offset:offset+4], "little")
        for reg, x in [(1, offset), (2, data)]:
            emit(reg=reg)
            for bit in range(32):
                if x & (1 << bit):
                    emit(13, a=reg, m=ONE, pos=bit, reg=reg)
        emit(a=2, dst=1)
        emit(a=1, m=1, mem=2)
    emit(1, m=ONE, dst=16, stack=1)
    for _ in range(63):
        emit(1, m=FOUR, dst=16, stack=1)
    emit(dst=18)
    words[pc-1] |= 4 << 60  # NPC = 0, enter native mode.
    for opcode, left, target, move in [(0x49,3,31,0), (0x4a,1,30,2), (0x2d,3,16,1)]:
        dispatch[opcode] = pc
        emit(a=255, left=left, dst=target, stack=move)
        words[pc-1] |= 4 << 60

sys.stdout.buffer.write(struct.pack("<4sI4096Q1024H", b"C32U", 4, *words, *dispatch))
