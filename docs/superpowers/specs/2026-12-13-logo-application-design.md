<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Logo for CONS-32

**Application proposal · 13 December 2026** · [Language design](2026-12-13-logo-language-design.md)

A child turns on the machine. A little green turtle waits in the middle of a sheet
of paper. The cursor is already at `?`. Type `FD 100` and press Enter. Watch the
turtle walk up the page, leaving a line behind it. Press Up, change 100 to 20,
and try again. No project setup, lesson selection or file name comes first.

![Two proposed Logo screens. The first offers a forward command. In the second a child has stepped through three sides of a square and can predict the fourth.](2026-12-13-logo-workspace.svg)

The same **/BIN/LOGO** runs by itself or in a desktop window. Both presentations
teach the same language. Neither needs a shell for editing, help, saving or loading.
The child can spend an entire session at the prompt. The editor, book and inspector
are there when curiosity takes them further.

## One application, three ways in

| Where | Proposed entry | What happens on leaving |
| --- | --- | --- |
| Dedicated Logo disk | Boot with `SESSION=/BIN/LOGO` in `/SYS/BOOT.CFG` | Finish offers Save and start again, Start again or Cancel |
| Ordinary system without GUI | Enter `logo` at the foreground shell | Quit closes graphics and returns to the shell |
| Running desktop | Enter `logo` in MAIN or launch the same program from a desktop shortcut | Quit closes the Logo window and leaves the session running |

The shortcut is a proposed convenience. MAIN is the existing launch route.
Keep the normal system and GUI boot images unchanged in purpose. Build a separate
Logo image from each system image using the [GUI image recipe](../../../make/gui.mk)
as precedent. Only that copy changes the session. A personal disk should be created
once and reused. Clearly label temporary demonstration launches as volatile in
the host launcher. A child must be able to reopen a saved program after a power cycle
on a personal disk. The [CREATE instructions](../../../spec/tools/create-v1.md)
show the current distinction.

Identify a dedicated session by its configured path and kernel parent, using
[SessionPath and TaskInfo](../../../spec/abi/kernel-v1.md#session). Keep Finish
inside Logo because the kernel relaunches a session that exits. Normal kernel
startup messages and failure recovery remain available. The dedicated disk keeps
the desktop out of the way while leaving the machine's access controls unchanged.

For an ordinary launch, discover the [GUI service](../../../system/libgui/protocol.h)
through [PortFind](../../../spec/abi/kernel-v10.md). If present, request a window.
If absent on a normal foreground system shell, open full screen. On a configured GUI
session with a missing service, explain the problem. Never turn a refused window,
stale service or lack of GUI memory into a surprise full-screen takeover. A failed
dedicated start should report the cause and allow the existing supervisor to recover.

## The child's workspace

Use one 480 × 448 working area, centred at (80,16) in 640 × 480 standalone mode.
Keep the margins quiet. The GUI requests just the working area. A default half-width
desktop split can show it. LIBGUI clips smaller panes without telling the client
the new size. Keep the keyboard controls working and explain how to enlarge a pane
in desktop help. Never rescale a drawing when a pane changes shape.

| Rows | Contents |
| --- | --- |
| 0–31 | Logo, File, Book, Editor and a small turtle button for the inspector |
| 32–351 | 480 × 320 paper. The turtle has a head, feet and a contrasting outline that shows which way it faces |
| 352–415 | Two lines of recent conversation and a focused command line. Scroll back for earlier output |
| 416–447 | Run or Pause, Step, Stop, Reset and a speed slider with labelled ends |

Use the machine's 8 × 16 font, large hit areas, focus outlines and a text label for
each action. Place keyboard focus back at the prompt after each immediate instruction.
Keep the turtle still while thinking. Animate walking feet and turning while moving.
Its nose points at the heading. Neither the turtle nor its shadow marks the paper.
Use a thin contrasting outline even when the shell matches the ink.

The inspector is optional. It shows X, Y, heading with a compass arrow, pen up/down
or erase, colour swatch and number, and the current instruction. Clicking a coordinate
on the paper while inspecting reports it without moving the turtle. The speed control
has Walk, Cruise and Instant positions. Speed affects only drawing presentation.
A program's final ink, pose and numeric output must agree for fixed inputs at all speeds.

### Interaction contract

| Action | Keyboard | Behaviour |
| --- | --- | --- |
| Do it | Enter at `?` | Execute the entry. Collect multiline lists and TO definitions. Up/Down recall editable history |
| Book | F1 | Open or close the current page. Selecting a word offers its reference and an example |
| Editor | F2 | Toggle between paper and source, retaining the cursor and scroll position |
| Inspect | F3 | Toggle the floating inspector |
| Run | F5 | Submit the prompt if it contains text, otherwise run the editor. When paused, continue |
| Pause | F5 while running | Freeze the current action and its remaining time. Resume at the same point |
| Step | F6 | Start as for Run, or pause and advance to the next observable instruction boundary |
| Stop | Escape while active | Cancel evaluation, sound, input or a wait. Keep the drawing so far, source and definitions |
| Reset | Ctrl+R | Stop, clear the paper and restore the initial turtle, pen and edge mode. Offer Undo Reset |
| Save | Ctrl+S | Save the program. Offer to include recent prompt work if it is missing from the editor |
| Back | Escape while idle | Cancel an unfinished entry or close the current panel. Never quit by accident |

Tab and Shift+Tab visit controls. Enter activates a focused button, arrows adjust
speed and move through lists. Keep desktop F10–F12 for the session. During an active
run, Stop takes priority over closing panels. A program waiting for an answer owns
ordinary typing. READWORD and READLIST use the prompt, READCHAR takes one character.
Ignore the Enter that launched the program. Discard unconsumed program keystrokes
on return to editing. A child's answer never becomes a new program by accident.

Step executes one primitive command, including its animation, then pauses before
the next one. Descend through calls, loops and branches. Highlight the active source
span and show the current procedure and repeat index. A pure calculation, empty loop
or recursion without a drawing must still pause at a bounded evaluation checkpoint.
For `REPEAT 4 [FD 60 RT 90]`, the first step ends at [0 60] facing north, the
second turns east, and the eighth returns to [0 0] facing north. Step through a wait
or read by satisfying it normally or press Stop.

Distinguish the language's `STOP`, which can return from one procedure, from the
red Stop button, which cancels the whole run. During a partial move, Stop keeps
the last painted sample and its continuous pose. During a turn it keeps the angle
reached. A pause retains the original path and remaining work. Resume must never
round a partially drawn line into a different path.

## Growing from the prompt to a program

The history drawer offers **Keep** on one command or a selected sequence. Copy
the exact source into the editor. Omit output, answers and failed entries. Keep
definitions in the editor automatically. Show which lines have already been kept.
A child who drew something interesting by accident can take it home as a program.

Open the editor over the paper with F2. Provide a movable text cursor, click and
drag selection, indentation, bracket matching, undo/redo, local copy and paste,
and line numbers. In a GUI window also exchange plain text through the
[session clipboard](../../../spec/abi/libgui-v1.md#session-clipboard). Reject oversize
pastes as a unit. In either mode, paste only inserts text. Run switches to the paper
with a small current-line strip and restores the source position on return.

- **Prompt** works against the last successfully installed definitions and current
  state. If the editor has newer definitions, show that fact and offer Check.
- **Check** installs a valid set of definitions without running top-level commands.
  Removing a definition removes that word on successful Check. Preserve the last
  working revision on failure. Check an outstanding draft before merging a prompt TO.
- **Run program** checks the entire draft first, then executes its top-level commands
  once in source order. Preserve the current paper, variables and pose. Put `CS`
  in examples that require clean paper. A definitions-only program suggests a call
  with example inputs and leaves the turtle waiting.
- **New** offers to save work before clearing source, definitions, globals, history,
  drawing and random state. **Reset** only resets the drawing. **Undo Reset**
  restores one previous sheet and pose until the next drawing change or New.

Errors name the word and a possible next action. Keep the offending line editable,
with a caret under the relevant span. Offer **Show me** to open the matching book page.

| Entry | Message |
| --- | --- |
| `FORWRD 20` | “I don't know FORWRD. Did you mean FORWARD?” |
| `FD` | “How far should I go? Try FD 50.” |
| `RT [90]` | “RIGHT needs a number. Try RT 90.” |
| `PRINT :SIDE` with no binding | “SIDE has no value yet. Try `MAKE "SIDE 40`.” |
| Missing END while checking | “SQUARE starts on line 3. Put END on a line of its own.” |
| Excessive recursion | “TREE keeps calling itself. When should it stop?” |

For a nested error, show the innermost line and let the child expand the calls that
led there. For generated code, show the list and highlight the RUN or APPLY that
started it. Never silently fix a program. Keep committed output and completed
assignments after a runtime error. Discard unfinished calls and local bindings.

## A book you can draw in

The book opens beside a small preview on its own page. Each spread has a picture,
a short question, real editable Logo and **Try it**, **Step**, **Keep** and **Back**.
Use the same evaluator in a temporary lesson workspace. Suspend the child's workspace
at an idle boundary. Closing the page restores their exact paper, code, variables,
history and cursor. Keep copies the chosen source into the editor for review. Show
name conflicts before inserting. Never replace a child's definition silently.

| Page | Experiment | Question |
| --- | --- | --- |
| Meet the turtle | `FD 60`, then `BK 20` | Where is its nose pointing? |
| Corners | `REPEAT 4 [FD 60 RT 90]` | After three sides, which way should it go? |
| A trail of dots | `REPEAT 8 [PD FD 6 PU FD 10]` | Which numbers change the gaps? |
| A name for a shape | Define SQUARE, then call `SQUARE 35` and `SQUARE 70` | Can one word make two sizes? |
| Flower garden | Run FLOWER from the language design, change 12 petals to 18 | Why divide 360 by the number of petals? |
| A growing spiral | `REPEAT 50 [FD REPCOUNT * 2 RT 91]` | What changes at 90 degrees? |
| Talking pictures | `MAKE "WHO ASK [Your name?]` then `LABEL :WHO` | How can the same program greet a friend? |
| Turtle orchestra | `FOREACH "CHIME [60 64 67]` with CHIME defined to play a note and draw | Can you hear a triangle? |
| A list is a program | `MAKE "TURN [RT 90]` then `REPEAT 4 [FD 50 RUN :TURN]` | What if TURN says LT instead? |
| A tree grows | Run TREE from the language design and change its stopping size | How does the turtle find its way back? |

Bundle complete, editable examples and an A–Z reference on disk. Each example
includes its own definitions, a starting state and a tested result. Draw previews
from the examples. A lesson gives a prediction to try and a way back, without
scores, timers, compulsory progression or pop-ups on startup.

## Files and recovery

- **Save program** writes readable `.LGO` source under `/WORK/LOGO`. Offer a short
  suggested name, a list of existing programs and Save a copy. Allow saving a draft
  containing errors. Opening loads text for inspection and never runs it. Start a
  fresh workspace after checking for unsaved work. Run installs definitions.
  The language's SAVE and LOAD use these same actions at the idle prompt.
- **Save picture** stores the 480 × 320 indexed sheet separately, with paper colour
  and palette indices. Omit all overlays. Offer it for prompt-only art. Explain
  that a picture alone cannot teach the turtle the steps. Neither operation silently
  serialises live variables, a running stack or an unanswered question.
- Track source, unkept commands and picture changes independently. Before replacing
  or discarding work, offer Save, Discard and Cancel for outstanding changes.
  A failed save stays dirty. Show the path after success. Limit names to a valid
  single [disk component](../../../spec/disk/fat-v2.md) including the extension.
- Validate lengths before reading. Compare the [FileStat](../../../spec/abi/kernel-v1.md#files-and-directories)
  stamp before overwriting and offer Save a copy on change. Use one FileWrite for
  replacement. The disk needs room for both chains. Stamp checking cannot exclude
  a simultaneous writer between calls. Never delete the last save to make space.
- An external pane close can bypass the prompt. On an observed close, stop execution
  and attempt recovery copies of dirty source, prompt history and paper under a fresh
  recovery name, then release the window. Report failures to the launching console.
  Offer recovery on next launch without executing anything. Forced task termination,
  power loss and a full or volatile disk can still lose unsaved work.

## Guest architecture

Implement in guest C99 or HolyC32 under [system/](../../../system/) following
[ADR 0010](../../adr/0010-phase5a-platform-and-compiler.md). Use a dedicated Logo
reader and evaluator. All words, lists, numeric operations and drawing run on CONS-32.
The simulator supplies its ordinary devices. No change to the ISA, machine timing,
kernel or desktop protocol is proposed.

| Component | Responsibility |
| --- | --- |
| Reader and procedure table | Preserve source spans, validate headers, resolve arity, stage checked revisions |
| Evaluator | Explicit continuation stack, dynamic bindings, primitive dispatch and interruptible work |
| Value store | Immutable words, lists and source references held by bounded handles |
| Turtle and paper | Fixed-point pose, incremental line and turn state, clipping and indexed ink |
| Workspace | Prompt, source, history, files, book, controls and error navigation |
| Display adapters | Translate input and publish the same composed view in either presentation |

Keep Logo recursion off the guest C stack. Store evaluation frames for unfinished
inputs, instructions, procedures, repeated lists and pending results. A frame owns
its current source span and dynamic environment. Use an explicit work stack for
nested list parsing, traversal and printing as well. A nonmoving, incremental
mark-and-sweep collector traces globals, procedures, active frames, suspended lessons,
pending actions and temporary values. Use a write barrier during marking. Drop cached
parses before reporting exhaustion. Reserve space to report an error and return to
the prompt even when no new Logo value fits.

### Keeping Stop available

Each turn drains input, handles Stop first, advances pending time or drawing work,
runs a bounded evaluation slice, then presents changed content. Idle turns sleep.
Bound every inner loop, including a long line, list comparison, parse, collection,
empty REPEAT and output scroll. Yield between bounded chunks. Check elapsed guest
time as well as operation count. A wait, sound or read parks a continuation.
Input editing and the Stop control stay live. Only one evaluation owns the paper.

Aim to poll every 10 ms of guest time during evaluation and show a delivered Stop
within 150 ms on the normal 16 MHz configurations. These are measurement targets.
Report input-to-poll, poll-to-cancel and cancel-to-visible separately. An unavailable
GUI server, blocked file operation or dropped event cannot meet an unconditional
deadline. Keep saves out of active evaluation. Test the actual eight-event window
queue under load. Keep the Stop button visible and accept repeated Escape presses.

- **Standalone.** Use [LIBGFX](../../../spec/abi/libgfx-v3.md) for an explicit buffered
  640 × 480 session on either device. Use EventAvail/GetEvent and follow the
  [Robo Maze pointer pattern](../../../examples/lisp/robo-maze/manual.c) on console 1.
  Draw the pointer here only. Close the session and undo pointer opt-in on exit.
  Upload changed rectangles from RAM with gfx_raster_copy and track stale regions
  on both pages. Rebuild after device loss from the retained paper and interface.
- **Window.** Use one [LIBGUI](../../../spec/abi/libgui-v1.md) window on its owning task.
  Poll even between presents. Compose a complete image for each back buffer, reacquire
  it after a successful swap, coalesce updates and retry BUSY without losing input.
  A lost window triggers recovery and gui_close. The GUI owns the physical pointer,
  palette and display. Use theme indices 0–15 and the same logical indices standalone.
  Match [FRIENDLY](../../../system/themes/FRIENDLY.THM) in standalone mode.
  Other desktop themes change the displayed RGB.
- **Audio.** Claim [LIBSND](../../../spec/abi/libsnd-v1.md) only at the first audible
  command. If busy, offer muted playback with the same timing and a visible note.
  Stop voices on interruption and silence them while paused. The kernel claim lasts
  until task exit even after snd_shutdown. Explain this in help for desktop musicians.

### Working budget

Initial limits to validate on a [16 MiB machine](../../adr/0016-memory-layout.md).
Keep storage in page-pool runs and account for fragmentation. These are design
estimates, excluding executable code, libraries, kernel and other applications.

| Reservation | KiB |
| --- | ---: |
| Paper, one reset undo and one suspended lesson sheet | 450 |
| Two 480 × 448 GUI images, before protocol header and page rounding | 420 |
| Source, draft, editing history and conversation | 256 |
| Words, lists, procedures and parse cache across both workspaces | 1,024 |
| Evaluation stacks, collector work queue and scratch space | 256 |
| Total for the windowed case before overhead | 2,406 |

Replace the GUI images with a 300 KiB full-screen staging buffer in standalone mode.
Cap editable source at 32 KiB per workspace and call depth initially at 256.
Preflight space for a lesson before suspending the child's work. Keep the child's
undo sheet when entering a lesson by reserving an additional 150 KiB if needed.
On exhaustion, explain which limit was reached and keep the current work editable.

A V2 [320 × 240 PAINTER copy](../../research/perf-log.md#native-v2-gui-transfers)
already measured 291,106 clocks before submission. At 16 MHz, 60 Hz allows about
266,667 clocks per frame. A 480 × 448 window therefore needs measurement early.
Batch motion samples and skip redundant presents. Measure the real LIBGUI path
separately from PAINTER. Do not tie distance, steps or correctness to frame rate.

## Verification

These acceptance checks apply to the future implementation.

1. Boot a dedicated disk, launch from the ordinary shell and launch inside the GUI
   on both V1 and V2. Confirm cursor focus, pointer mapping, a visible first line
   after `FD 100`, and the correct Finish or Quit behaviour. Verify the GUI shell
   and other panes remain usable. Exercise a clipped pane and keyboard-only recovery.
2. Run the [language examples](2026-12-13-logo-language-design.md#conformance-examples)
   on the guest. Compare paper bytes, pose and output across speeds and adapters.
   Capture actual displayed pixels separately, including a mid-move turtle, pen-up
   travel, turns, page flips, endpoint and no trails from overlays.
3. Step the square eight times. Interrupt a large line, `FOREVER []`, runaway recursion,
   a read, a repeating note and a long WAIT. Measure cancellation. Run another command
   without restarting. Pause and resume halfway through a diagonal and compare ink.
4. Run every lesson from disk. Change an example, undo it, Keep it, save it, reboot a
   persistent disk, load and run it in the other presentation. Check that Back alone
   restores an unrelated drawing and a variable with the same name as a lesson input.
5. Exercise a bad definition, an exhausted heap, a full disk, a changed file stamp,
   overlapping projects, unavailable audio, a refused window and forced pane close.
   Check recoverable work and release of pages, event ports and device claims on exit.
6. Measure first draw, key echo, animation cadence, Stop latency and peak memory with
   the GUI populated and with a bare system. Record the graphics configuration, guest
   clocks and published frames. Verify at minimum V2 TRAM as well as defaults.

The first implementation should prove the two display paths, input, an interrupted
walk and a matching square on the machine. Follow with the full evaluator and
conformance suite, then the editor, persistence, book and audio. Deliver the
complete environment only after the child can travel from the first command to a
saved original procedure and back on both paths.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
