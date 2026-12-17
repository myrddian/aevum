#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build fixed-work private-register programs and their independent answers."""
from pathlib import Path
import sys

# Every pair uses the same instruction widths, including the trip count.
# The hot loop carries the accumulator and remaining count in registers.
jobs = {
    "add": (["LIT 7", "ADD"] * 8, lambda x: x + 56),
    "mul": (["LIT 3", "MUL"] * 4, lambda x: x * 81),
    "div": (["LIT 23", "ADD", "LIT 3", "DIVU"], lambda x: (x + 23) // 3),
    "mix": (["LIT 3", "DIVU", "LIT 6", "LIT 7", "MUL", "ADD"], lambda x: x // 3 + 42),
    "compare": (["LIT 1", "XOR", "LIT 1", "LT"], lambda x: int((x ^ 1) < 1)),
}


def generate(job, count):
    if job == "move":
        # Both source data and the cost of verifying the last word are
        # constant. The short and long copies differ by 3,072 words.
        size = 1024 if count == 20 else 4096
        return ["LIT.long 0x100000", "LIT 73", "LIT.long 4096", "FILLW", "DROP",
                "LIT.long 0x200000", "LIT.long 0x100000", f"LIT.long {size}", "MOVEW", "DROP",
                f"LIT.long {0x200000 + size * 4 - 4}", "LOAD", "HALT"], 73
    code, step = jobs[job]
    result = 1
    for _ in range(count):
        result = step(result) & 0xffffffff
    return (["LIT 1", f"LIT.long {count}", "loop:", "SWAP", *code, "SWAP", "LIT 1", "SUB",
             "DUP", "JZ done", "JMP loop", "done:", "DROP", "HALT"], result)


if __name__ == "__main__":
    lines, expected = generate(sys.argv[1], int(sys.argv[2]))
    Path(sys.argv[3]).write_text(".version 7\n" + "\n".join(lines) + "\n")
    print(expected if expected < 2**31 else expected - 2**32)
