# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Reboot the same personal Logo disk in both presentations."""

import os
from pathlib import Path
import subprocess
import tempfile

from logo import Logo, boot, key


def prepare(home, mode):
    args = ["sh", "tools/logo-session.sh", mode, "--prepare"]
    subprocess.run(args, check=True, env=dict(os.environ, LOGO_HOME=str(home)))
    return home / "v2.img"


def create(app):
    app.send(events=key(65))
    app.send('MAKE "SIZES [30 [40 50]]\n')
    app.send('TO UPWARD :N\nFD :N\nEND\n')
    app.send('SETPC 3 UPWARD FIRST :SIZES\n')
    app.expect(240, 162, 11)
    app.expect(240, 182, 3)
    app.send(events=key(224)[:1] + key(10) + key(224)[1:])
    app.expect(80, 106, 3)  # matching thumbnail
    app.click(140, 324)  # New
    app.expect(240, 172, 7)
    app.send("SETPC 8 RT 90 FD 60\n")
    app.expect(270, 192, 8)
    app.click(358, 12)  # My work
    app.expect(86, 110, 8)
    app.expect(240, 106, 3)
    app.click(240, 124)  # previous page
    app.expect(240, 182, 3)
    app.expect(270, 192, 7)
    app.expect(329, 14, 11)  # autosave finished


def practice(app):
    app.click(444, 12)
    app.expect(240, 132, 12)
    app.send("PU FD 60\n")
    app.expect(240, 132, 11)
    app.expect(380, 8, 1)  # no Next: walking to the end alone is insufficient
    app.click(194, 14)  # Retry
    app.send("FD 35\n")
    app.expect(100, 297, 12)
    app.expect(400, 297, 13)
    app.send("FD 25\n")
    app.expect(380, 8, 11)
    app.send("\n")
    app.expect(320, 132, 12)  # corner
    app.click(32, 12)
    app.expect(240, 182, 3)
    app.expect(320, 132, 7)
    app.send("UPWARD ")  # interrupted prompt, persisted without running
    # Green from the previous edit is still visible until the new
    # prompt is painted. Observe pending, then saved, before reboot.
    app.expect(329, 14, 10)
    app.expect(329, 14, 11)


def resume(app):
    app.expect(240, 162, 11)
    app.expect(240, 182, 3)
    app.send("FIRST LAST :SIZES\n")
    app.expect(240, 122, 11)
    app.expect(240, 141, 3)
    app.click(444, 12)
    app.expect(320, 132, 12)  # saved challenge progress
    app.send("FD 60 RT 90 FD 85\n")
    app.expect(325, 132, 11)
    app.expect(380, 8, 1)  # overshoot
    app.click(194, 14)
    app.send("SETXY 0 60 SETX 80\n")
    app.expect(380, 8, 11)  # equivalent program
    app.click(32, 12)
    app.expect(240, 122, 11)
    app.send(events=key(59))
    app.send(events=key(224)[:1] + key(4) + key(224)[1:])
    app.send("FOREVER [")
    app.expect(329, 14, 11)


def draft(app):
    app.expect(36, 120, 1)  # still in the editor, unfinished source intact
    app.send(events=key(59))
    app.expect(240, 122, 11)
    app.send(events=key(224)[:1] + key(10) + key(224)[1:])
    app.expect(246, 110, 8)
    app.click(240, 124)
    app.expect(270, 192, 8)
    app.expect(300, 192, 11)
    app.expect(329, 14, 11)


def corrupt(disk, home):
    # A damaged latest project must not destroy another project or be run.
    bad = home / "broken"
    bad.write_bytes(b"LWS1" + bytes(128))
    subprocess.run(["build/aevum-disk", disk, "write", bad, "/WORK/LOGO/DESK/002.LWS"], check=True)


def start(home):
    """What a start that only prepares the disk returns and says on stderr."""
    done = subprocess.run(["sh", "tools/logo-session.sh", "studio", "--prepare"], text=True,
                          stderr=subprocess.PIPE, stdout=subprocess.DEVNULL,
                          env=dict(os.environ, LOGO_HOME=str(home)))
    return done.returncode, done.stderr


def old_disk(home):
    """An older v1.img is named at every start and never changed."""
    home.mkdir()
    old, disk, lock = home / "v1.img", home / "v2.img", home / "v2.img.lock"
    notice = (f"{old} is an older Logo disk that is no longer opened.\n"
              "It has been left as it is.\n")
    assert start(home) == (0, "")
    assert start(home) == (0, "")
    disk.unlink()
    old.write_bytes(bytes(range(256)) * 16)
    for _ in ("v1.img alone", "both disks"):
        assert start(home) == (0, notice)
        assert disk.exists() and old.read_bytes() == bytes(range(256)) * 16
    old.unlink()
    lock.mkdir()
    code, said = start(home)
    assert code == 1 and str(lock) in said and "remove" in said.lower(), said
    assert lock.is_dir()


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    old_disk(root / "old")
    disk = prepare(root, "studio")
    with boot(disk) as machine:
        logo = Logo(machine, "logo")
        create(logo)
        practice(logo)
    prepare(root, "gui")
    with boot(disk) as machine:
        resume(Logo(machine, "gui", fresh=False))
    prepare(root, "studio")
    with boot(disk) as machine:
        draft(Logo(machine, "logo", fresh=False))
    corrupt(disk, root)
    with boot(disk) as machine:
        logo = Logo(machine, "logo", fresh=False)
        logo.expect(36, 120, 1)
        logo.send(events=key(59))
        logo.expect(240, 122, 11)
    print("Logo personal disk, gallery, progress, drafts and recovery passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
