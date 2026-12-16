# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Counterfactual miss counts on a *fixed* RTL sector stream.

Only use on read-only textures with no scratch claims. Numerical multipass
workloads invalidate sectors and require the actual coherence machinery.
"""

import sys


def fills(sectors, sets=64, ways=2, folded=False, fifo=False):
    directory = [{} for _ in range(sets)]
    misses = 0
    for sector in sectors:
        line = sector >> 2
        index = line ^ (line >> 6) if folded else line
        bank = directory[index % sets]
        bit = 1 << (sector & 3)
        if line in bank:
            mask = bank[line] if fifo else bank.pop(line)
        else:
            if len(bank) == ways:
                del bank[next(iter(bank))]
            mask = 0
        if not mask & bit:
            misses += 1
        bank[line] = mask | bit
    return misses


def main(path):
    with open(path, encoding="ascii") as source:
        sectors = [int(line, 16) for line in source]
    print("Cold directory fills on fixed sector stream",
          "probes", len(sectors), "distinct", len(set(sectors)),
          "direct", fills(sectors), "xor", fills(sectors, folded=True),
          "fifo", fills(sectors, fifo=True), "4way", fills(sectors, sets=32, ways=4),
          "32KiB", fills(sectors, sets=32), "128KiB", fills(sectors, sets=128))


if __name__ == "__main__":
    main(sys.argv[1])
