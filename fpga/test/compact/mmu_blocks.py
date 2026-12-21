#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build guests where a line block faults in mid-chunk on a user page (ADR 0073 rule 3).

User pages 4 and 5 map physical 0xb000 and 0xc000, which the image fills with a pattern.
One page starts unmapped or read-only. The handler checks the operands the fault committed,
maps both pages writable and resumes at PC. The guest then compares every word around both
ranges with a memmove of the pattern, after exactly one fault."""
from mmu_resume import (Asm, boot, image, COUNT, EQ, FRAME, HALT, HANDLER, JZ, LOAD, OK, RDCTX,
                        ROOT, STORE, ADD, AND, WRCTX)
from mmu_guest import store
from mmu_restart import LOW, HIGH

MOVEW, MOVEB, FILLB, MOVER, MOVEK = 0x3e, 0x3f, 0x41, 0x46, 0x48
PAGE4, BOUNDARY = 0x80004000, 0x80005000
LOAD_ABSENT, STORE_ABSENT, STORE_DENIED = 0x82, 0x8a, 0x8b
BACKWARD = 0x80000000


def pattern():
    """Both data pages, a distinct word at each user address."""
    words = [((PAGE4 + 4 * index) * 0x9e3779b1) & 0xffffffff for index in range(2048)]
    return bytearray(b''.join(word.to_bytes(4, 'little') for word in words))


def progress(dst, src, count, size, absent, denied=None):
    """Return the first faulting unit and the operands it commits: dst, src, count."""
    backward = dst > src and dst < src + count * size
    order = range(count - 1, -1, -1) if backward else range(count)
    for unit in order:
        load, stored = src + unit * size, dst + unit * size
        if absent(load):
            status = LOAD_ABSENT
        elif absent(stored) or (denied and denied(stored)):
            status = STORE_ABSENT if absent(stored) else STORE_DENIED
        else:
            continue
        if backward:
            return status, (dst, src, (unit + 1) | BACKWARD)
        return status, (dst + unit * size, src + unit * size, count - unit)
    raise ValueError('no fault')


def handler(halt, status, operands):
    """Check the committed operands of the one expected fault, then map both pages writable."""
    kernel = Asm(HANDLER)
    kernel.arg(RDCTX, 25).lit(0x96).i(EQ).ref(JZ, 'fault')
    kernel.finish(halt, extra=[(COUNT, 1)])
    kernel.mark('fault').arg(RDCTX, 25).lit(status).i(EQ).ref(JZ, 'stop')
    kernel.lit(OK).i(LOAD).expect(FRAME + 80, len(operands))
    for index, value in enumerate(operands):
        kernel.expect(FRAME + 84 + 4 * index, value)
    kernel.lit(OK).i(STORE)
    for addr, value in (LOW, HIGH):
        kernel.lit(value).lit(addr).i(STORE)
    kernel.lit(ROOT).arg(WRCTX, 24)
    kernel.lit(COUNT).i(LOAD).arg(1, 1).i(ADD).lit(COUNT).i(STORE).resume()
    kernel.mark('stop').lit(0).i(HALT)
    return kernel.link()


def block(name, code, dst, src, count, mapped, status, operands):
    """Run one block with only the mapped pages present. Check the destination and a word
    either side: nothing else is written."""
    size = 4 if code == MOVEW else 1
    data = pattern()
    start, end = dst - PAGE4, dst + count * size - PAGE4
    if code == FILLB:
        data[dst - PAGE4:dst - PAGE4 + count] = bytes([src]) * count
    else:
        data[dst - PAGE4:dst - PAGE4 + count * size] = data[src - PAGE4:src - PAGE4 + count * size]
    user = Asm(0x80001000)
    user.lit(dst).lit(src).lit(count).mark('move').i(code).lit(0).i(EQ)
    verify(user, data, (start & ~3) - 4, end + 4).mark('halt').i(HALT)
    setup = b''.join(store(addr, value) for addr, value in mapped)
    image(name, boot(setup), user.link(), handler(user.labels['halt'], status, operands), pattern())


def verify(user, data, start, end):
    """AND each word of [start, end) with its expected value, from the page 4 offset."""
    for offset in range(start, end, 4):
        user.lit(PAGE4 + offset).i(LOAD).lit(int.from_bytes(data[offset:offset + 4], 'little')).i(EQ)
        user.i(AND)
    return user


def rect(name, code, desc, src, mapped, status):
    """A rectangle of four 64-byte rows, two chunks for MOVER words, with one page missing or
    read-only. The handler checks that the operand is still the descriptor. The check runs two
    rows past the end, where a replay from a half-updated descriptor would write."""
    dst, width, rows, stride = PAGE4 + 0x600, 64, 4, 128
    key = pattern()[src - PAGE4 + 3] if code == MOVEK else 0
    data = pattern()
    for index, value in enumerate([dst, src, stride, stride, width, rows, 0, key]):
        data[desc - PAGE4 + 4 * index:desc - PAGE4 + 4 * index + 4] = value.to_bytes(4, 'little')
    initial = bytes(data)
    for row in range(rows):
        at, start = dst - PAGE4 + row * stride, src - PAGE4 + row * stride
        for column in range(width):
            if code == MOVER or initial[start + column] != key:
                data[at + column] = initial[start + column]
    user = Asm(0x80001000)
    user.lit(desc).mark('move').i(code).lit(0).i(EQ)
    verify(user, data, dst - PAGE4 - 4, dst - PAGE4 + (rows + 2) * stride).mark('halt').i(HALT)
    setup = b''.join(store(addr, value) for addr, value in mapped)
    kernel = handler(user.labels['halt'], status, (desc,))
    image(name, boot(setup), user.link(), kernel, initial)


def move(name, code, dst, src, count, mapped):
    """A move whose fault and committed operands follow from the mapped pages."""
    size = 4 if code == MOVEW else 1
    present = {LOW[0]: PAGE4, HIGH[0]: BOUNDARY}
    pages = [present[addr] for addr, _ in mapped]
    absent = lambda addr: addr & ~0xfff not in pages
    denied = lambda addr: any(present[a] == addr & ~0xfff and not value & 4 for a, value in mapped)
    status, operands = progress(dst, src, count, size, absent, denied)
    block(name, code, dst, src, count, mapped, status, operands)


if __name__ == '__main__':
    readonly = (HIGH[0], HIGH[1] & ~4)
    move('block-movew-source', MOVEW, BOUNDARY - 44, BOUNDARY - 40, 40, [LOW])
    move('block-movew-dest', MOVEW, BOUNDARY - 40, PAGE4 + 0x100, 40, [LOW])
    move('block-movew-readonly', MOVEW, BOUNDARY - 44, BOUNDARY - 40, 40, [LOW, readonly])
    move('block-movew-backward', MOVEW, BOUNDARY - 76, BOUNDARY - 80, 40, [HIGH])
    move('block-moveb-forward', MOVEB, BOUNDARY - 53, BOUNDARY - 50, 100, [LOW])
    move('block-moveb-backward', MOVEB, BOUNDARY - 56, BOUNDARY - 61, 100, [HIGH])
    # A fill keeps its chunk's starting operands: a replay stores the same bytes again.
    block('block-fillb', FILLB, BOUNDARY - 37, 0xa5, 80, [LOW], STORE_ABSENT,
          (BOUNDARY - 5, 0xa5, 48))
    # Rule 4: the descriptor crosses the boundary and its upper page is read-only, so the
    # entry's store-back faults before any transfer.
    for name, code in (('block-mover', MOVER), ('block-movek', MOVEK)):
        rect(name, code, BOUNDARY - 12, PAGE4 + 0x100, [LOW, readonly], STORE_DENIED)
    # A fault inside a transfer: row 3 of the source is on the missing page. The chunk replays
    # from the descriptor, which still holds its start.
    for name, code in (('block-mover-transfer', MOVER), ('block-movek-transfer', MOVEK)):
        rect(name, code, PAGE4 + 0x40, BOUNDARY - 0x140, [LOW], LOAD_ABSENT)
