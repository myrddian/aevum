<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 Logo roadmap

A child should be able to start with `FD 100`, invent a word to draw a flower, then use
their own words to build animations, games and musical instruments. The goal is to make
Logo a first-class programming language alongside Lisp, C and HolyC32 on CONS-32.

Keep the first screen simple. The same `/BIN/LOGO` ships on the default V2 images and the legacy V1 images.
Typing `LOGO` opens a window if the desktop is running and goes full screen from the
ordinary shell. A personal disk can boot straight to the turtle. Both presentations
share the interpreter, editor, lessons and saved work on that disk.

| Priority | Milestone | Status on 13 December 2026 | What a child can do |
| --- | --- | --- | --- |
| 1 | Personal workspace | Implemented | Come back to a drawing and unfinished code |
| 2 | Interactive tutorial | Implemented | Solve a drawing challenge in more than one way |
| 3 | Visual debugging | Implemented | Step through a program and watch a variable change |
| 4 | Richer turtle graphics | Next | Make several turtles draw, stamp and animate a scene |
| 5 | Games and music | Planned | Write a playable game or musical instrument in Logo |
| 6 | Language completeness | Planned | Use a broader, documented dialect with predictable results |
| 7 | Performance | Planned | Draw smoothly, run larger programs and stop promptly |

## What works today

Try `FD 100 RT 90` at the prompt. Repeat that pair four times and you have a square.
In a fresh editor, turn the square into a petal and give the whole drawing a name.

```logo
TO FLOWER :SIZE
  REPEAT 12 [
    REPEAT 4 [FD :SIZE RT 90]
    RT 30
  ]
END

FLOWER 80
```

Change the size, predict what will happen, then run it again. The first three milestones
let a child keep that experiment, learn the commands and see why the picture changes.

### 1. Personal workspace

**My work** shows picture previews and lets a child make an independent copy before
experimenting. Autosave preserves the paper, editor, prompt, history and global variables
within the [workspace limits](../../../spec/tools/logo-v1.md#my-work). Reopening a project
restores its state without running the code.

The [workspace test](../../../tests/integration/gui/logo_workspace.py) boots the same
personal disk in both modes, checks a draft after a restart and exercises recovery from a
damaged project. The ordinary `run-gui` targets use temporary disks.

### 2. Interactive tutorial

**Learn** offers six challenges covering movement, turning, pen control, squares,
repetition and colour. The [checker](../../../system/logo/targets.c) looks at the marks
on the paper. On the first challenge, `FD 35` earns a hint to try `FD 25`. Both commands
together solve the same problem as `FD 60`. Practice has its own paper and the next
session remembers progress. The **Book** adds ten editable examples.

### 3. Visual debugging

Press **Step** on a blank project to borrow the growing spiral example. After the first
turn, the highlighted `MAKE` changes `SIDE` from 20 to 24. Ask how far the turtle will
move next. F6 steps, F3 reveals the full drawing, F5 continues and F7 stops.

The debugger shows the active word, procedure, call depth, innermost repeat counter
and local and global names. Try the recursive tree in the Book and follow `SIZE` as
the calls return. The [guest test](../../../tests/integration/gui/logo_debug.py)
checks the visible highlights and values in both presentations.

## What comes next

### 4. Richer turtle graphics

Start with two independently controlled turtles. Give each its own position, heading,
pen and visibility. Keep a single default turtle so existing drawings still work.
Then add filled shapes, stamps, custom turtle designs and animation.

**Completion check.** Make a garden with two turtles. One draws filled leaves while
the other stamps flowers, then moves without leaving a trail. Step through the program,
check which turtle owns each move and reopen the project with its designs intact.

### 5. Games and music

Build on the existing keyboard, mouse, `NOTE`, `TONE` and `PLAY` commands. Add controls
for held and released keys, collision detection and timed movement that can continue
while a sound plays. Keep the game rules in editable Logo procedures.

**Completion check.** Write a game in Logo where a turtle catches falling stars.
Each catch changes the score and plays a note. Let the child change the tune and game
speed, then stop and restart without stuck keys or lingering sound. Reuse the same
input and sound support to make a keyboard instrument.

### 6. Language completeness

Compare the [implemented dialect](../../../spec/lang/logo-v1.md) with the
[language design](../specs/2026-12-13-logo-language-design.md). Record supported
forms, aliases, omissions and intentional differences. Expand the vocabulary alongside
examples and conformance tests for parsing, arithmetic, scope, recursion, lists as
programs, higher-order procedures, errors and recovery.

**Completion check.** Run the same programs through the host language tests and the
guest. Compare results, diagnostics, turtle position and ink. Include old saved programs
and check that a rejected edit leaves the previous definition callable.

### 7. Performance

The [interrupted walk test](../../../tests/integration/gui/logo.py) samples the Run
button every 125,000 guest clocks after sending Escape. On V2 it first showed the idle
button after 3,000,000 clocks full screen and 2,625,000 in a tiled window on the current build.
At 16 MHz those observations are about 188 ms and 164 ms. Both exceed the 150 ms design target.

Measure first draw, key echo, animation cadence, execution time, peak memory and Stop
latency on both devices, full screen and with other desktop panes open. Include minimum
V2 TRAM. Separate input delivery, cancellation and the first visible stopped frame.
Use the measurements to choose where to shorten work between input polls.

**Completion check.** Exercise a long movement, deep recursion, a large list, an empty
loop and a waiting program. At 16 MHz, aim to poll every 10 ms of guest time and show
a delivered Stop within 150 ms, as specified in the
[application design](../specs/2026-12-13-logo-application-design.md#keeping-stop-available).
Record the measured times and verify identical final ink and pose across speed settings.

## Verification for every milestone

Run `make test-logo` on both graphics versions and `make test` before committing.
Run `make test-desktop` for desktop changes. Keep the [user guide](../../../spec/tools/logo-v1.md),
guest help and language reference in sync. Check that a child can still open `LOGO`,
draw a square, turn it into a procedure, save it and run it in the other presentation.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
