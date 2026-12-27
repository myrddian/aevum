# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The disks of the file explorer's tests, and running their checks, each on a copy of its own."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from about import disk_tool, shell_run  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import IMAGE, settle  # noqa: E402

BUILD = Path("build")
LONG = "A name of exactly forty characters X.TXT"
BIG = bytes(i * 7 & 255 for i in range(200_000))
FILES = {"A.TXT": b"first\n", "B.TXT": b"second\n", "DATA.BIN": bytes(range(256)) * 20, "BIG.BIN": BIG, LONG: b"long\n",
         "GAME.BAS": b"10 PRINT 1\n", "MIX/A.TXT": b"other\n", "MIX/IN/C.TXT": b"inner\n", "TO/IN/D.TXT": b"kept\n"}


def put(disk, path, data):
    source = disk.with_name("source")
    source.write_bytes(data)
    disk_tool(disk, "write", source, path)


def prepare(disk):
    """/WORK gets FILES."""
    for folder in ("MIX", "MIX/IN", "TO", "TO/IN"):
        disk_tool(disk, "mkdir", f"/WORK/{folder}")
    for name, data in FILES.items():
        put(disk, f"/WORK/{name}", data)


def fill(disk, spare):
    """Fills disk but for about spare bytes: a file of each size that fits, from the largest down."""
    put(disk, "/SPARE", bytes(spare))
    data = disk.with_name("data")
    for bits in range(24, 8, -1):
        data.write_bytes(bytes(1 << bits))
        for i in range(2):
            subprocess.run([BUILD / "aevum-disk", disk, "put", data, f"/F{bits}{i}"], capture_output=True)
    disk_tool(disk, "rm", "/SPARE")


def names(disk, path):
    out = subprocess.run([BUILD / "aevum-disk", disk, "ls", path], check=True, capture_output=True, text=True).stdout
    return sorted(line.split("\t")[0].rstrip("/") for line in out.splitlines())


def content(disk, path):
    out = disk.with_name("out")
    disk_tool(disk, "get", path, out)
    return out.read_bytes()


def shell(m):
    return boot_shell(m.tool, lambda: settle(m, 1))


def sound(m, console):
    """The guest's own check finds no fault on the disk."""
    printed = shell_run(m, console, "fsck")
    assert printed == ["fsck: 0 problems"], printed


def run(checks, name):
    """checks: name: (make the disk or None, check, look at the disk afterwards or None, more options)."""
    make, check, after, more = checks[name]
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "files.img"
        shutil.copyfile(IMAGE, disk)
        prepare(disk)
        options = more(Path(tmp)) if more else ()
        if make:
            make(disk)
        with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", disk, *options, *(() if after else ("--disk-volatile",)),
                     "--graphics", "v2") as m:
            settle(m, 8)
            check(m)
        if after:
            after(disk)
    print("PASS files", name)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
