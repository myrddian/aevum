<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Logo navigation and manual implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let a child use every part of Logo from the keyboard, with the keys shown on screen and a manual to read, with or without the GUI.

**Architecture:** One pure function lists the buttons of the current screen. Drawing, mouse clicks and Tab all use that list, so they cannot disagree. A second pure module splits the manual file into pages. Both are tested on the host, and guest tests then drive the real program using only keys.

**Tech stack:** C in the `aevumcc` C99 subset, host C tests, Python guest tests over `build/aevum-mcp`.

**Spec:** [logo-navigation-design.md](logo-navigation-design.md)

## Global constraints

- Logo behaves the same full screen without the GUI and in a desktop window. Nothing may need the desktop, LIBGUI, LIBKIT or a mouse.
- No LIBKIT work in this branch.
- Show no hint for F9, F10, F11 or F12.
- The drawing stays 480 × 320 at y 32 to 351. The `.LWS` format does not change.
- Manual lines are at most 56 printable ASCII characters. Hint lines are at most 57.
- Follow [coding-standard.md](coding-standard.md): files stay under 400 lines and functions under 60.
- Existing shortcuts stay, except F3 as **Next** in Learn.
- Buttons keep their present position, because the existing tests click them by coordinate.
- Run `make test` before each commit.

## Review focus

Each of these has a test in the task named.

1. A letter typed while a button is outlined goes into the prompt or editor, and the outline clears (task 3).
2. A run that starts or ends while a button is outlined never leaves the outline on an unusable button (task 3).
3. Tab pressed on the editor's buttons moves the outline and does not also indent the program (task 3).
4. A disk without `LOGOBOOK.TXT` shows a message and stays on the Book choices (task 5).
5. **Cancel** or Esc in a question returns to the screen that asked, with the typed file name intact (task 4).

## Files

| File | Responsibility |
| --- | --- |
| `system/logo/controls.h`, `controls.c` (new) | The button list and hint for a screen, without drawing or device calls |
| `system/logo/navigate.c` (new) | The outline: moving it, pressing it and finding a button under the pointer |
| `system/logo/manual.h`, `manual.c` (new) | Split manual text into chapters, pages and examples |
| `system/logo/shelf.c` (new) | The Book choices and the manual reader screen |
| `system/logo/input.c`, `toolbar.c`, `gallery.c`, `book.c` | Lose their coordinate tests and use the list |
| `system/logo/render.c`, `panels.c`, `coach.c` | Draw buttons and hints from the list |
| `system/help/LOGOBOOK.TXT` (new) | The manual |
| `tests/logo/controls.c`, `tests/logo/manual.c` (new) | Host tests |
| `tests/integration/gui/logo_keys.py` (new) | Keyboard-only guest test |

## Task 1: The button list

**Files:** create `system/logo/controls.h`, `system/logo/controls.c`, `tests/logo/controls.c`; modify `make/logo.mk`.

**Produces:**

```c
#define MAX_CONTROLS 24
typedef struct {
    int panel, entries, files, pictures;
    bool learning, trial, solved, running, paused, session, draft, reference;
    bool reading, sample; /* manual: a page is open, and it has an example */
} Screen;
typedef struct {
    int x, y, w, h, action, colour;
    const char *name, *key, *hint;
} Control;
int list_controls(const Screen *screen, Control *out); /* usable buttons, in Tab order */
const char *screen_hint(const Screen *screen);         /* hint with no button outlined */
```

`controls.h` also takes the panel enum from `studio.h`, adds `SHELF` and `MANUAL` to its end, and defines one `ACT_` name for each button. It includes no guest header, so the host can compile it.

The list holds the screen's own buttons first, then the bottom bar from Run to Speed, then the top bar from left to right. A question lists only its own buttons, so neither bar is drawn behind it. The speed slider counts as one button, `Speed` with key `F8`. While the debugger is paused, the F3 **Paper** or **Watch** button replaces the top bar. `SHELF` lists Examples, Manual and Word book. `MANUAL` lists Prev, Next, Try it (only with `sample`), Chapters (only with `reading`) and Back; Prev and Next appear only with `reading`.

- [ ] **Step 1: Write the failing host test.** It loops over every panel with each combination of `learning`, `trial`, `running` and `paused` that Logo can reach, and asserts:

```c
assert(n > 0 && n <= MAX_CONTROLS);
assert(c->x >= 0 && c->x + c->w <= 480 && c->y >= 0 && c->y + c->h <= 448);
assert(!overlaps(c, other));
assert(strlen(c->hint) <= 57 && strlen(screen_hint(&s)) <= 57);
assert(!strstr(c->hint, "F9") && !strstr(c->hint, "lick"));
```

It also asserts these exact action lists, ignoring the bars except where named: a question gives Cancel, Save as, then Replace or Discard, and no bars; My work gives Prev, New, Copy mine, Back and Next, with Copy mine left out when `pictures` is 0; History with no entries has no Keep all; a running program gives Pause, Step, Stop, Reset and Speed, and no top bar buttons.
- [ ] **Step 2:** Add `build/logo-controls` to `make/logo.mk` and to `test-logo`. Run `make build/logo-controls`. Expected: it fails because `list_controls` is missing.
- [ ] **Step 3:** Implement the tables, using the coordinates now in `render.c`, `panels.c`, `gallery.c` and `coach.c`. Bottom buttons become 32 high at y 416.
- [ ] **Step 4:** Run `build/logo-controls`. Expected: `Logo controls passed`.
- [ ] **Step 5:** Run `make test`, then commit `List Logo's buttons in one place`.

## Task 2: Shortcuts and hints on screen

**Files:** modify `render.c`, `panels.c`, `coach.c`, `gallery.c`; test `tests/integration/gui/logo_keys.py`.

**Consumes:** task 1. **Produces:** `void screen_now(Screen *out)` and `void draw_controls(void)`. `focus` keeps its present numbering in this task, so `draw_controls` maps it to the bar buttons. Task 3 replaces that mapping.

- [ ] **Step 1: Write the failing guest test.** `shows_keys(app)` compares the pixel rows of the F5 label under Run (x 8 to 71, y 432 to 447) and of the hint line (y 400 to 415) with the same text drawn from the font file. Expected text at the empty prompt: `Enter: draw it   Up: last line   Tab: buttons`.
- [ ] **Step 2:** Add the target `test-logo-keys`, run it and see it fail on the missing label.
- [ ] **Step 3:** Draw every button through `draw_controls`, with the name on the first row and the key on the second. Put the two output lines at y 352 and 368, the prompt at 384 and the hint at 400. `notice` keeps replacing the second output line.
- [ ] **Step 4:** Reword the "click" messages in `coach.c` and `panels.c`, for example `Hint shows the code next.` and `Pick a line to keep in your program.`
- [ ] **Step 5:** Run `make test-logo-keys test-logo`. Take a screenshot of every screen in both presentations and check for clipped or crowded text.
- [ ] **Step 6:** Run `make test`, then commit `Show Logo's shortcuts and a hint line`.

## Task 3: One set of keys

**Files:** create `navigate.c`; modify `input.c`, `toolbar.c`, `book.c`, `gallery.c`, `studio.h`.

**Produces:**

```c
void focus_move(int step);           /* outline the next usable button, wrapping */
void focus_clear(void);
bool focus_press(void);              /* false when nothing is outlined */
int control_under(int x, int y);     /* index in the list, or -1 */
void perform(int action);            /* the one dispatcher for keys, Tab and mouse */
```

`focus` stores the outlined button's `ACT_` value, so a list that changes cannot shift the outline to a neighbour. If that action leaves the list, the outline clears. From the main area, Tab outlines the first button in the list and Shift+Tab the last. On the paper and in the editor the first is Run.

- [ ] **Step 1: Write the failing guest tests** in `logo_keys.py`: `walks_every_screen` presses Tab until the outline returns to its start and compares the count with the list; `letter_returns_to_typing`, `outline_survives_a_run` and `editor_tab_does_not_indent` cover review focus 1 to 3. In the editor, Esc outlines Run and a second Esc shows the paper.
- [ ] **Step 2:** Run `make test-logo-keys`. Expected: it fails in My work, whose buttons Tab cannot reach today.
- [ ] **Step 3:** Implement. Tab enters the buttons, arrows and Tab move, Enter presses, Esc leaves. A `\t` character is ignored while a button is outlined. Send mouse clicks through `control_under` and `perform`, and delete `menu_click`, `menu_positions` and the coordinate branches they replace.
- [ ] **Step 4:** Run `make test-logo-keys test-logo`. Expected: both pass, with every old coordinate click still working.
- [ ] **Step 5:** Run `make test`, then commit `Use the same keys on every Logo screen`.

## Task 4: Safe questions, Esc and Delete

**Files:** modify `files.c`, `input.c`; test `logo_keys.py`.

- [ ] **Step 1: Write the failing guest tests.** `enter_never_replaces` saves TRIP, changes the program, saves as TRIP again and presses Enter in the question. The file on the exported disk must hold the first version, and the Save screen must return with `TRIP` still typed. `escape_clears_first` types `FD 5` in Learn and presses Esc: the prompt is empty and the challenge is still showing. `f3_is_not_next` solves a challenge, presses F3 and stays on it. `delete_forward` types `FD 990`, presses Left twice and Delete, and then Enter draws 90 steps.
- [ ] **Step 2:** Run them and see each fail.
- [ ] **Step 3:** Remember the asking panel in `confirm` and `save`, outline Cancel when a question opens, and restore that panel on Cancel or Esc. Clear a nonempty draft before leaving Learn or an example. Ignore F3 in Learn. Handle scan 76 at the prompt.
- [ ] **Step 4:** Run `make test-logo-keys test-logo test`. Commit `Make Logo's questions and Escape safe`.

## Task 5: The manual

**Files:** create `system/help/LOGOBOOK.TXT`, `manual.h`, `manual.c`, `shelf.c`, `tests/logo/manual.c`; modify `book.c`, `system/help/LOGO.TXT`, `system/help/INDEX.TXT`, `make/logo.mk`.

**Format:** a line starting `= ` opens a chapter, a line holding only `-` starts a new page, and lines starting with four spaces are the page's example. A page has at most 16 lines.

**Produces:**

```c
int manual_chapters(const char *text);
int manual_pages(const char *text);
int manual_chapter_page(const char *text, int chapter);
bool manual_page(const char *text, int page, char *body, int size, char *example, int room);
void shelf_view(void);    /* Examples, Manual, Word book */
void manual_view(void);
void try_example(const char *code); /* runs on practice paper, as Try it does */
```

- [ ] **Step 1: Write the failing host test.** Over the real `LOGOBOOK.TXT` it asserts 14 chapters, the 56 character and 16 line limits, that every example runs without an error in the interpreter, and that each name in `words.c` begins a line of chapter 13. The test's stubs give fixed answers to examples that read input. SAVE and LOAD do not work on practice paper, so the manual shows them as ordinary text and not as an example. The file is under 32,768 bytes.
- [ ] **Step 2:** Write `manual.c` and the 14 chapters from the design. Use short sentences, one idea to a page, and an example a child can change. Check each statement against `spec/lang/logo-v1.md` and the source.
- [ ] **Step 3:** Run `make build/logo-manual && build/logo-manual`. Expected: `Logo manual passed`.
- [ ] **Step 4: Write the failing guest tests.** F1, Enter opens the examples. F1, Right, Enter opens the manual, Enter opens a chapter, Right turns a page and Enter tries its example. `missing_manual` removes the file from a test disk and expects `The manual is not on this disk.` with the Book choices still showing.
- [ ] **Step 5:** Implement `shelf.c`. Read `/SYS/HELP/LOGOBOOK.TXT` into a static buffer of `SOURCE + 1` bytes each time the manual opens. Do not use `listing`, which autosave and the editor overwrite. Leaving an example tried from the manual returns to the same manual page. Update `author` in `logo.py` for the extra Enter after F1.
- [ ] **Step 6:** Run `make test-logo-keys test-logo test-tools`, then `make test`. Commit `Add the Logo manual`.

## Task 6: Whole journeys and documentation

**Files:** modify `logo_keys.py`, `spec/tools/logo-v1.md`, `docs/software/programs.md`, `docs/guide/games-and-demos.md`, `docs/guide/README.md`, `docs/GAPS.md` if it lists a gap this closes; create `docs/guide/logo.md`.

- [ ] **Step 1:** Add `journey(app)`, which sends no pointer event: new picture, solve challenge 1, try an example, read a manual page, save a program and quit. Run it full screen from the shell with no GUI, and in a DESKTOP window.
- [ ] **Step 2:** Update the specification and guides to match the screens. `docs/guide/logo.md` links to the manual and does not repeat it.
- [ ] **Step 3:** Mark the design as built and list anything that changed. This plan is deleted after the whole-branch review, not in this task.
- [ ] **Step 4:** Run `make test-all`. Expected: every suite passes.
- [ ] **Step 5:** Commit `Document Logo's navigation and manual`.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
