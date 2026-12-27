# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Limits how many machines the suites that start several of them run at once."""

from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import time

# make test-all sets the limit to its number of jobs.
LIMIT = int(os.environ.get("AEVUM_TEST_MACHINES") or os.cpu_count())


@contextmanager
def slot():
    """One of the LIMIT places that all these suites share. A place is a locked file, which the system
    unlocks when its process ends, however it ends."""
    folder = Path("build/machine-slots")
    folder.mkdir(exist_ok=True)
    files = [open(folder / str(i), "w") for i in range(LIMIT)]
    try:
        while True:
            for file in files:
                try:
                    fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except BlockingIOError:
                    continue
                yield
                return
            time.sleep(0.1)
    finally:
        for file in files:
            file.close()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
