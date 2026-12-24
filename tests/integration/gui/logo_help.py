# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check that help logobook prints the whole manual in the shell, from its first line to its last."""

from pathlib import Path
import shutil
import tempfile

from logo import boot


def printed(machine, last):
    """Every line that passes over the screen until the last one, read as it scrolls by."""
    seen = []
    for _ in range(2000):
        machine.step(100_000)
        lines = machine.tool("console_cells", id=1)["lines"]
        ended = last in lines
        # The lowest line may be only half printed, and its start can read like another line.
        seen += [line for line in (lines if ended else lines[:-1]) if line not in seen]
        if ended:
            return seen
    raise AssertionError(("the manual does not end", seen[-3:]))


if __name__ == "__main__":
    want = Path("system/help/LOGOBOOK.TXT").read_text().splitlines()
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "shell.img"
        shutil.copyfile("build/system-v2.img", disk)
        with boot(disk) as m:
            for _ in range(3):
                m.step(50_000_000)
            m.tool("console_send", id=1, events=[0x07000000 | ord(c) for c in "help logobook\n"])
            seen = printed(m, want[-1])
    for title, end in (("= 1 Finding your way around", "= 2 Moving the turtle"),
                       ("= 7 Words and lists", "= 8 Making choices")):
        start = want.index(title)
        # printed() lists a line once, so leave out those that an earlier chapter also has.
        chapter = [line for line in want[start:want.index(end)] if line and line not in want[:start]]
        places = [seen.index(line) for line in dict.fromkeys(chapter)]
        assert len(places) > 40 and places == sorted(places), (title, "is out of order")
    print("help logobook passed:", len(seen), "different lines")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
