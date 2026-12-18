<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0048. Boot the object desktop on the default image

13 December 2026. Implemented.

## Context

[ADR 0045](0045-default-v2-hosts.md) selected Graphics V2 for the host but
kept shell startup on the system disk. This gave users different sessions
depending on which filename they opened. A theme setting alone cannot start
the window manager.

## Decision

Use `build/default.img` for interactive V2 startup. Its session is
`/BIN/GUI` with `DESKTOP=ON` and `THEME=FRIENDLY`. The floating shell
is available immediately. Produce the compatibility names `system.img`
and `gui.img` from the same prepared desktop disk as independent copies.

Use `build/shell.img` for direct console startup and tests that drive the
kernel shell. Keep versioned build inputs, V1 sessions and the tiled GUI
fixture available. The kernel still reads the session from the disk.

## Consequences

The desktop regression checks byte equality and boots the default image
without sending input. Existing personal disks keep their session settings.
The Windows launchers keep their original writable filenames.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
