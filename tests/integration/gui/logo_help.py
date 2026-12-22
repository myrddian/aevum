# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check that help logobook prints the whole manual in the shell, from its first chapter."""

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
        seen += [line for line in lines if line not in seen]
        if last in lines:
            return seen
    raise AssertionError(("the manual does not end", seen[-3:]))


if __name__ == "__main__":
    want = Path("system/help/LOGOBOOK.TXT").read_text().splitlines()
    first_chapter = [line for line in want[:want.index("= 2 Moving the turtle")] if line]
    with tempfile.TemporaryDirectory() as directory:
        disk = Path(directory) / "shell.img"
        shutil.copyfile("build/system-v2.img", disk)
        with boot(disk, "v2") as m:
            for _ in range(3):
                m.step(50_000_000)
            m.tool("console_send", id=1, events=[0x07000000 | ord(c) for c in "help logobook\n"])
            seen = printed(m, want[-1])
    places = [seen.index(line) for line in first_chapter]
    unique = [place for i, place in enumerate(places) if first_chapter.index(first_chapter[i]) == i]
    assert unique == sorted(unique), "the first chapter is out of order"
    print("help logobook passed:", len(seen), "different lines")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
