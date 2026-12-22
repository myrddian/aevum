<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Logo

Logo is turtle graphics for children: type `FD 100` and the turtle draws a line. This page is for readers of the repository. The child's own book is the [manual](../../system/help/LOGOBOOK.TXT), and the [Logo workspace](../../spec/tools/logo-v1.md) and [language](../../spec/lang/logo-v1.md) specifications have the details.

## Start it

| From | Do this | Logo opens |
| --- | --- | --- |
| The host, to keep the work | `make run-logo-v2` | Full screen, with no desktop |
| The host, to keep the work | `make run-logo-gui-v2`, then F10, `logo` and Enter | In a window |
| The shell, with no desktop running | `logo` | Full screen |
| The desktop | F10, `logo` and Enter, or click the **Logo** object | In a window |
| A shell on the desktop | `logo` | In a window |

Ctrl+Q quits. Under `make run-logo-v2` Logo is the whole session, so there Ctrl+Q saves and shows My work. The same targets without `-v2` start the obsolete `emulator_1` profile.

## Find the keys

Logo needs no mouse and is the same full screen and in a window. Most buttons in the two bars show their key, and the line above **Run** tells what to press on the current screen. Tab goes to the buttons, Enter presses the outlined one and Esc goes back. In the editor Tab indents, and Esc goes to the buttons. The specification has [every button and key](../../spec/tools/logo-v1.md#buttons-and-keys).

## Open the manual

In Logo, press F1, choose **Manual** and press Enter. In the shell, `help logobook` prints all of it, `more /SYS/HELP/LOGOBOOK.TXT` shows one screen at a time and `help logo` prints a single page of keys.

Edit `system/help/LOGOBOOK.TXT` to change the manual. The [file format](../../spec/tools/logo-v1.md#manual-file) is small, and `build/logo-manual` checks that each page fits and each example runs.

## Where work is saved

Logo saves the open picture and program by itself in `/WORK/LOGO/DESK` on the guest disk. The square beside **My work** turns green when that is done. Programs and pictures saved by name go to `/WORK/LOGO`.

The four `run-logo` targets keep that disk on the host, as `v1.img` or `v2.img` in `$HOME/.aevum/logo`. Set `LOGO_HOME` to use another folder, for example one for each child. `make run-gui` starts from a copy of the disk that is thrown away. See [Keeping your work](../../spec/tools/logo-v1.md#keeping-your-work).

The desktop's close box does not ask about a changed example, as Esc and Ctrl+Q do. Logo saves the change as `RECOVER1.LGO`, or the next free number, in `/WORK/LOGO`.

## Tests

`make test-logo`, part of `make test`, runs all of these. The guest tests run full screen and in a window on the obsolete `emulator_1` and `emulator_2` display profiles, with the V1 and V2 images. `test-logo-journey` also runs both ways on `--graphics v2`, the V2 hardware that `make run-logo-v2` uses. `test-logo-help` and the check of the desktop's close box run on `emulator_2` only.

| Target | What it checks |
| --- | --- |
| `test-logo-journey` | A whole visit with keys only: a new picture, a challenge, an example, the manual, a saved program and Quit |
| `test-logo-keys` | The keys and hints that each screen shows |
| `test-logo-walk`, `test-logo-outline` | Tab reaches each usable button, and what the outline does |
| `test-logo-typing` | Typing at the prompt and in the editor |
| `test-logo-safe`, `test-logo-leave` | Questions: no single key loses work or a changed example |
| `test-logo-manual`, `test-logo-tries` | Reading the manual, trying its examples, and a missing or damaged file |
| `test-logo-help` | `help logobook` prints the whole manual in the shell |
| `test-logo-workspace` | My work and drafts on one disk, full screen and then in a window |
| `test-logo-debug` | Step, and the watch panel |

It also runs `build/logo-language`, `build/logo-controls` and `build/logo-manual` on the host, and `logo.py` for drawing, sound and files in the guest. All guest tests of Logo together start at most one machine for each core, so `make -j` is safe.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
