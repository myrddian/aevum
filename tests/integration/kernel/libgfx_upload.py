# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run the V2 upload probe (libgfx-v2/upload.c) and compare its bitmaps with the bytes it sent.

Usage: libgfx_upload.py MCP KERNEL IMAGE. IMAGE holds the probe as /BIN/TST/GFXUP.
"""

import sys

from libgfx_pixels import FRAMES, Machine, Page


def image(index):
    """The probe's image."""
    return (3 + 7 * index + index // 256) % 256


def main():
    with Machine(*sys.argv[1:4], "--graphics", "v2") as machine:
        machine.await_prompt("/>")
        machine.line("run /BIN/TST/GFXUP")
        machine.await_state("show bitmaps", lambda rows: rows[-1:] == ["show bitmaps"])
        machine.step(FRAMES)
        page = Page()
        for y in range(41):  # 4,100 bytes in five chunks
            page.row(0, y, [image(100 * y + x) for x in range(100)])
        for y in range(3):  # rows of 5 bytes, 7 apart in RAM from byte 1, each padded with zeros
            page.row(104, y, [image(1 + 7 * y + x) for x in range(5)] + [0, 0, 0])
        for y in range(30):  # the stepped upload, rows of 40 bytes 41 apart from byte 5
            page.row(112, y, [image(5 + 41 * y + x) for x in range(40)])
        page.compare(machine, "bitmaps")
        machine.key("n")
        machine.await_line("LIBGFX V2 upload checks passed")
        machine.await_line("exit 0")
    print("libgfx: upload chunks, zero padding, busy and locked uploads and bitmap frees passed")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
