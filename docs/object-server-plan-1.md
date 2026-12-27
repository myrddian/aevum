<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Object Interfaces and Class Registry Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Any LIBKIT object can be asked which interfaces it supports, and the GUI lists and finds classes from text files in `/SYS/CLASSES`.

**Architecture:** `KitClassTable` gains a `query` entry behind `kit_query`. The GUI reads one `.CLS` file for each class at start into a fixed array and answers three `gui.v1` requests from memory. LIBGUI wraps those requests. LIBKIT stays linked into each program, and `kit_create` does not use the registry until project 2.

**Tech Stack:** C99 for `aevumcc --isa=7`, HolyC32 for the GUI, C17 host tests, Python tests through `aevum-mcp`, GNU Make.

**Spec:** [object-server-design.md](object-server-design.md), project 1 of its [order of work](object-server-design.md#order-of-work).

**Renumbered on merging main:** the class requests that this plan numbers 18 to 20 are gui.v1 types 19 (list), 20 (find) and 21 (rescan), because main uses 18 for `GUI_STATUS_GET`.

**Replaced in part:** the `gui.v1` class requests and their LIBGUI calls that this plan adds were replaced by the object server of [plan 1b](object-server-plan-1b.md).

## Global Constraints

- The registry describes classes and nothing else. No setting, preference or program state goes in it.
- A class lookup never searches the disk. Only a scan does: at start, on `desktop` in the Run box, and on a rescan request.
- A `.CLS` file is at most 512 bytes. The registry holds at most 64 classes.
- Class names are 1 to 15 printable ASCII bytes without spaces, commas or `/`, and are case sensitive.
- An invalid file disables only its own class. The GUI starts whatever the folder holds.
- A `SERVER=app` module path starts with `/SYS/`.
- `KIT_OBJECT_V1` tables are not accepted after this change. Every table in the repository moves to `KIT_OBJECT_V2`.
- Follow [coding-standard.md](coding-standard.md): 450 lines a file, 100 a function, 120 columns. Copy the licence header and SPDX footer of a neighbouring file: LGPL in `system/libgui` and `system/libkit`, GPL elsewhere. Headers in `compiler/runtime/include` follow `aevum_gui.h`.
- Timing is measured in `make bench-*` targets, never in a test.
- `make test` passes before every commit, and `make test-desktop` too when desktop code changed. Run `make test-all` once before the branch is offered for merge.

## Review Focus

1. A class file saved with CRLF line ends, or without a final newline, loads as if it had plain ones. (Task 3)
2. A file that is not a class file, such as `README.TXT` in `/SYS/CLASSES`, is ignored without a message, and `foo.cls` in lower case is read. (Task 4)
3. A bad file that is corrected becomes a working class at the next rescan, without a restart. (Task 4)
4. A file with a NUL byte, or one longer than 512 bytes, is refused and is not read as its valid first part. (Task 4)
5. With more than 64 class files, the first 64 in name order work and the GUI says that the rest were left out. (Task 4)

## Files

| File | Change | Responsibility |
| --- | --- | --- |
| `system/libkit/kit.h`, `object.c` | Modify | `query`, `kit_query`, interface names |
| `system/libkit/list.c`, `tree.c`, `dialog.c` | Modify | Class checks in typed helpers |
| `compiler/runtime/include/aevum_class.h` | Create | `GuiClassInfo` and its limits, with no includes but `stdint.h` |
| `system/gui/class_file.HC` | Create | Parse one class file. No I/O and no GUI state |
| `system/gui/registry.HC` | Rewrite | Scan the folder, keep the classes, answer requests |
| `system/libgui/protocol.h`, `classes.c` | Modify, create | Requests 18 to 20 and their client calls |
| `system/classes/*.CLS` | Create | The 21 classes the system ships |
| `tests/integration/gui/kit_probe_query.c` | Create | Query and helper checks in the guest |
| `tests/integration/gui/class_file_test.c` | Create | Parser test on the host |
| `tests/integration/gui/class_probe.c`, `classes.py` | Create | Registry test in the guest |

---

### Task 1: Ask an object for an interface

**Files:**
- Modify: `system/libkit/kit.h`, `system/libkit/object.c`, `make/kit.mk` (`LIBKIT_NAMES`, `KIT_PROBE_PARTS`)
- Modify: every `KIT_OBJECT_V1` table: `system/libkit/*.c`, `system/create/{artview,codeview,mapview,studio}.HC`, `system/term/view.c`, `tests/integration/gui/*.c`
- Create: `tests/integration/gui/kit_probe_query.c`
- Test: `tests/integration/gui/kit_probe.c`, `kit_probe.h`, `kit.py`

**Interfaces:**
- Produces, in `kit.h`:

```c
#define KIT_OBJECT_V2 2 /* replaces KIT_OBJECT_V1, which is removed */
#define KIT_IFACE_VIEW "view"
#define KIT_IFACE_PROPS "props"
/* Last entry of KitClassTable. Null means that kit_query answers from the table itself. */
const void *(*query)(KitObject *self, const char *interface);
/* The interface's table, whose first word is its version, or null. */
const void *kit_query(KitObject *object, const char *interface);
```

- [ ] **Step 1: Write the failing test.** Add `query` to `KIT_PROBE_PARTS`, `void check_query(void);` to `kit_probe.h`, a call after `check_register_create()` in `kit_probe.c`, and `"query_default", "query_custom", "query_null"` to `EXPECTED` in `kit.py`. In `kit_probe_query.c`, define a class `QueryProbe` whose `query` returns `&extra` (a `static const uint32_t extra[] = {1}`) for `"extra"` and null for all else. Assert through `report`:

```c
/* query_default: b is a Button, s a Stack */
kit_query(b, KIT_IFACE_VIEW) == b->table && kit_query(b, KIT_IFACE_PROPS) == b->table &&
    kit_query(b, "persist") == 0
/* query_custom: q is a QueryProbe */
kit_query(q, "extra") == extra && kit_query(q, KIT_IFACE_VIEW) == 0
/* query_null */
kit_query(0, KIT_IFACE_VIEW) == 0 && kit_query(b, 0) == 0
```

- [ ] **Step 2: Run it to see it fail.** Run `make test-libkit`. Expected: the probe does not compile, because `kit_query` is not declared.
- [ ] **Step 3: Implement `kit_query` in `object.c`.** A non-null `query` gives the whole answer. Otherwise `view` returns the table when any of `measure`, `place`, `draw` or `event` is set, and `props` when `get` or `set` is. Export `kit_query` in `LIBKIT_NAMES`.
- [ ] **Step 4: Move every table to `KIT_OBJECT_V2`.** Positional tables need only the new macro, because a missing last entry is null. Check: `grep -rn KIT_OBJECT_V1 system tests` prints only the comment in `system/gui/registry.HC`, which task 4 rewrites.
- [ ] **Step 5: Run the tests.** Run `make test-libkit test-create test-gui-v2-menus`. Expected: all pass.
- [ ] **Step 6: Update the docs.** Add `kit_query` to the Objects row in `docs/software/libraries.md`, with one sentence on `view` and `props`.
- [ ] **Step 7: Commit.** `git commit -m "Let a LIBKIT object say which interfaces it supports"`

### Task 2: Check the class in every typed helper

**Files:**
- Modify: `system/libkit/list.c`, `system/libkit/tree.c`, `system/libkit/dialog.c`
- Test: `tests/integration/gui/kit_probe_query.c`, `kit.py`

**Interfaces:**
- Consumes: `check_query` from task 1.
- Produces: no new names. `kit_list_add` and `kit_tree_add` return -1 for a null or wrong object, `kit_dialog_panel` returns an empty rectangle, and the others do nothing.

- [ ] **Step 1: Write the failing test** `helper_wrong_class`, and add it to `EXPECTED`. Copy a Button's `b->table->size` bytes into a 128-byte array, call each helper on the Button, and assert:

```c
kit_list_add(b, "x", 0) == -1 && kit_tree_add(b, -1, "x", 0, 0) == -1 && kit_dialog_panel(b).w == 0
/* after these and kit_list_clear(b), kit_tree_expand(b, 0, true), and all five on a null object: */
memcmp(before, b, b->table->size) == 0
```

- [ ] **Step 2: Run it to see it fail.** Run `make test-libkit`. Expected: `FAIL helper_wrong_class`, or the probe ends in a trap.
- [ ] **Step 3: Add the checks** in the form `kit_stack_add` uses, `!list || list->table != &kit_list_class`, to `kit_list_clear`, `kit_list_add`, `kit_tree_expand`, `kit_tree_add` and `kit_dialog_panel`, and to `kit_dialog_accept`, which only LIBKIT calls. In `kit_tree_add`, take the node's address only after the check.
- [ ] **Step 4: Run the tests.** Run `make test-libkit test-create`. Expected: all pass.
- [ ] **Step 5: Commit.** `git commit -m "Check the class in LIBKIT's list, tree and dialog helpers"`

### Task 3: Read a class file

**Files:**
- Create: `compiler/runtime/include/aevum_class.h`, `system/gui/class_file.HC`, `system/classes/*.CLS`
- Create: `tests/integration/gui/class_file_test.c`
- Modify: `make/gui.mk` (target `test-class-file`, also a prerequisite of `test`)

**Interfaces:**
- Produces, in `aevum_class.h`:

```c
#define GUI_CLASSES_MAX 64
#define GUI_CLASS_FILE_MAX 512
enum { GUI_SERVER_APP = 1, GUI_SERVER_PROCESS = 2, GUI_SERVER_PROGRAM = 3, GUI_SERVER_DESKTOP = 4 };
enum { GUI_RUN_NONE = 0, GUI_RUN_WINDOW = 1, GUI_RUN_CONSOLE = 2 };

/* One class. Every string ends in a NUL, and an absent key leaves it empty. */
typedef struct GuiClassInfo {
    char name[16];
    uint32_t version;
    uint32_t server;
    uint32_t run;
    char label[32];
    char icon[16];
    char code[96];
    char interfaces[64]; /* as written: names with commas between */
    char files[32];      /* suffixes in upper case with commas between */
} GuiClassInfo;
```

- Produces, in `class_file.HC`: `I32 ClassParse(GuiClassInfo *out, U8 *text)`. It ends lines in place. It returns 0 for a valid file, the number of the first bad line, or -1 when each line is valid but the file as a whole is not. `out` is all zero unless it returns 0.

**Rules that the design leaves to this plan:**

| Key | Required | Valid value |
| --- | --- | --- |
| `CLASS` | Always | As in the global constraints |
| `VERSION` | Always | Decimal digits, 1 to 65535 |
| `SERVER` | Always | `app`, `process`, `program` or `desktop` |
| `NAME`, `ICON` | Except for `app` | 1 to 31 and 1 to 15 printable ASCII bytes |
| `CODE` | Except for `desktop`, which must not have it | An absolute path of at most 95 bytes. For `app` it starts with `/SYS/` |
| `INTERFACES` | No | At most 63 bytes: names of 1 to 15 bytes from `a-z` and `0-9`, with commas between |
| `FILES` | No | At most 31 bytes: a dot and 1 to 7 letters or digits, with commas between |
| `RUN` | No, and only for `program` | `window` (the default there) or `console` |

Blank lines and lines that start with `#` pass. A trailing CR and trailing spaces are dropped, as `ThemeLine` does.

- [ ] **Step 1: Write the failing test.** Follow `diag_test.c`: define the HolyC types, but with `typedef char U8`, so that the record's `char` fields match. Include `aevum_class.h` and `class_file.HC`. Cover:

| Input | Result |
| --- | --- |
| The sprite example in the design | 0, and `name`, `server == GUI_SERVER_PROCESS`, `code`, `files` equal `.SPR,.PX` |
| The same with CRLF, and without its last newline | 0 with an equal record |
| `FILES=.spr` | 0, `files` equals `.SPR` |
| `SERVER=program` without `RUN` | 0, `run == GUI_RUN_WINDOW` |
| Line 2 is `COLOUR=red`, line 2 has no `=`, line 2 repeats `CLASS` | 2 |
| `CLASS=` with 16 bytes, with a space, with a comma, with a slash, empty | 1 |
| `VERSION=0`, `VERSION=1x`, `VERSION=65536` | That line |
| `CODE=BIN/X` | That line |
| No `VERSION`; `SERVER=desktop` with `CODE`; `app` with `CODE=/BIN/X`; `RUN` with `process` | -1 |
| An empty text | -1 |

The test then opens each file named in `argv`, parses it and fails unless the result is 0.

- [ ] **Step 2: Add the target and see it fail.** `test-class-file` compiles with `$(CC) $(C17_FLAGS) -idirafter compiler/runtime/include` and runs `build/class-file-test $(GUI_CLASS_FILES)`, where `GUI_CLASS_FILES = $(sort $(wildcard system/classes/*.CLS))`. Run `make test-class-file`. Expected: `class_file.HC` is missing.
- [ ] **Step 3: Implement `ClassParse`,** one small function for each kind of value, as `theme.HC` has. Use only what C and HolyC32 share, with no string literals as statements.
- [ ] **Step 4: Write the 21 class files.** Each is named for its class in upper case.
  - LIBKIT's 14, `Stack Split Tabs Label Button IconBar Tooltip ScrollBar StatusLine Tree List TextField Dialog FileDialog`: `VERSION=1`, `SERVER=app`, `CODE=/SYS/LIB/LIBKIT.MOD`. `INTERFACES` is `view` or `view,props`, as `kit_query` answers for that class. The module arrives in project 2, and the GUI does not check that `CODE` exists.
  - `program console listener folder shadow`: `VERSION=1`, `SERVER=desktop`, a `NAME`, and the icon that `objects.HC` seeds for that kind, or `files`.
  - `document`: `NAME=Document`, `ICON=files`, `SERVER=program`, `RUN=console`, `CODE=/BIN/EMACS`.
  - `sprite`: `NAME=Sprite`, `ICON=paint`, `SERVER=program`, `RUN=window`, `CODE=/BIN/PIXEL`, `FILES=.SPR,.PX`.
- [ ] **Step 5: Run the test.** Run `make test-class-file check`. Expected: pass.
- [ ] **Step 6: Commit.** `git commit -m "Add the class file format, its parser and the system's classes"`

### Task 4: Serve the registry from the files

**Files:**
- Rewrite: `system/gui/registry.HC`
- Create: `system/libgui/classes.c`, `tests/integration/gui/class_probe.c`, `tests/integration/gui/classes.py`
- Modify: `system/libgui/protocol.h`, `compiler/runtime/include/aevum_gui.h`, `system/gui/gui.h`, `system/gui/gui.HC`, `system/gui/service.HC`, `system/gui/commands.HC`, `make/gui.mk`, `Makefile` (the system image rule beside `/SYS/THEMES`)
- Modify: `tests/integration/gui/menu_probe.c`, `menus.py`

**Interfaces:**
- Consumes: `GuiClassInfo`, `GUI_CLASSES_MAX`, `GUI_CLASS_FILE_MAX` and `ClassParse` from task 3.
- Produces, in `protocol.h`. Request 16 and `GUI_CLASSES`, `GuiClass`, `GUI_CLASS_MAX`, `GUI_CLASS_NAME` and `GUI_CLASS_IN_APP` are removed, and 16 stays unused and answers `KERR_INVALID`:

```c
#define GUI_CLASS_LIST 18u   /* KSharedRange of GUI_CLASSES_MAX records. The reply's type is the count */
#define GUI_CLASS_FIND 19u   /* GuiClassFind. Fills one record. 0 or KERR_NOT_FOUND */
#define GUI_CLASS_RESCAN 20u /* Empty. Reads the folder again. The reply's type is the count */
typedef struct GuiClassFind {
    KSharedRange out; /* exactly one GuiClassInfo */
    char name[16];
} GuiClassFind;
```

- Produces, in `aevum_gui.h`, which includes `aevum_class.h`:

```c
/* The number of classes, in name order of their files. KERR_NO_SPACE when capacity is less, and
 * the count alone for a null out. */
int32_t gui_class_list(GuiClassInfo *out, int32_t capacity);
int32_t gui_class_find(const char *name, GuiClassInfo *out); /* 0, or KERR_NOT_FOUND */
int32_t gui_class_rescan(void); /* the new count */
```

- Produces, in `registry.HC`: `static U0 ClassesLoad(class GuiState *g)`, `static GuiClassInfo *ClassFind(U8 *name)`, and `static I32 ClassRequest(class GuiState *g, KMessage *msg)`, which replaces `ClassesQuery` for the three types. Project 3 uses `ClassFind`.

**How a scan behaves:**

- It lists `/SYS/CLASSES` with `DirList`, skips folders and names that do not end in `.CLS` in either case, sorts by name without regard to case, and reads the first 64.
- A read size over 512, a NUL byte or a parse error logs `GUI class error NAME.CLS:LINE` on console 1, as themes do, with 0 for a file that could not be read and -1 for a whole-file error.
- When two files claim one class, both are left out, and a third claim is too. When two classes claim one suffix, the later one loses only that suffix. Each logs `GUI class error NAME.CLS: duplicate`.
- After the scan it shows at most one bar message through `CmdlineMessage`, for the first problem: `Bad class file NAME.CLS`, `Over 64 classes`, or `No classes in /SYS/CLASSES`.
- It runs at the end of `GuiStart`, in `CommandDesktop` on its path without `mkdir`, and on request 20.

- [ ] **Step 1: Write the probe.** `class_probe.c` is a console program with LIBGUI and no window. It takes one verb:

| Verb | Prints |
| --- | --- |
| `list` | `CLASS name server run files` for each, then `COUNT n` |
| `find NAME` | `FOUND name code`, or `FIND -1` |
| `rescan` | `RESCAN n` |
| `add NAME FILE` | Writes a valid `document`-like class called NAME to `/SYS/CLASSES/FILE`, then `ADDED` |
| `fill N` | Writes N classes `z00`, `z01` and so on, then `FILLED` |
| `clear` | Deletes every file in the folder and then the folder, then `CLEARED` |
| `refuse` | `PASS name` for each malformed request below that returns `KERR_INVALID` |

`refuse` sends request 16, a list range of the wrong size, a find with no NUL in `name`, and a rescan with a payload.

- [ ] **Step 2: Write the failing test** `classes.py`, on the compact V2 desktop with `guest` from `compact_bench.py`. Put these on a copy of `build/default.img`: `BAD.CLS` (`CLASS=bad` alone), `DUP1.CLS` and `DUP2.CLS` (both `CLASS=twin`), `lower.cls` (class `lower`), `README.TXT`, `LONG.CLS` (a valid file with a comment that takes it to 513 bytes), `NUL.CLS` (a valid file followed by a NUL byte) and `SPR2.CLS` (class `rival`, `FILES=.SPR,.RIV`). Checks, in order:

```python
# listed: 21 shipped classes, lower and rival
assert count == 23 and not {"bad", "twin", "long", "nul"} & names
assert row("sprite").files == ".SPR,.PX" and row("rival").files == ".RIV"
assert {"GUI class error BAD.CLS:-1", "GUI class error DUP1.CLS: duplicate"} <= set(gui_log(m))
assert not any("README" in line for line in gui_log(m))
# find
assert "FOUND sprite /BIN/PIXEL" in out and "FIND -1" in out_for("Sprite")
# memory, not disk: add writes a file, and find fails until the rescan
# repaired: add bad BAD.CLS, rescan, find bad succeeds
# run box: add again AGAIN.CLS, then F10 "desktop", and find again succeeds
# limit: fill 64, rescan returns 64, "Over 64 classes" shows in the bar
# empty: clear, rescan returns 0, list prints COUNT 0, and the desktop still opens a shell
```

- [ ] **Step 3: Run it to see it fail.** Add `test-gui-v2-classes` with the prerequisites of `test-gui-v2-menus` plus `build/class-probe`, and make it a prerequisite of `test-gui-v2`. Run it. Expected: the probe does not link, because `gui_class_list` is missing.
- [ ] **Step 4: Implement `classes.c`** with `exchange` as in `clipboard.c`, and add the three names to `LIBGUI_NAMES` and the object to `build/libgui.o`. Each call makes, maps and closes its own shared range.
- [ ] **Step 5: Implement `registry.HC`.** If it passes 300 lines, put the scan in `class_scan.HC`. Keep the check that a range is no window, launch record or clipboard item. Clear the array before a scan. The GUI is one task, so no request sees a half-filled array.
- [ ] **Step 6: Install the files.** In the system image rule make `/SYS/CLASSES` and put each `$(GUI_CLASS_FILES)` file there, with the files as prerequisites, as `GUI_THEMES` does.
- [ ] **Step 7: Move the menu probe to the new calls.** Its `c` command lists through `gui_class_list`, tries `kit_create` only for `GUI_SERVER_APP`, and prints the server number where it printed `where`. In `menus.py`, assert 14 classes, all `PASS`. Drop `check_classes`, which `refuse` replaces, and lower the expected refusals from 11 to 10.
- [ ] **Step 8: Run the tests.** Run `make test-gui-v2-classes test-gui-v2-menus test-libkit test-class-file check`. Expected: all pass.
- [ ] **Step 9: Update the specification and docs.**
  - `spec/abi/libgui-v1.md`: a section on class files with the rules of task 3, requests 18 to 20, and 16 as retired.
  - `docs/software/libraries.md`: the three calls in LIBGUI's table.
  - `docs/software/programs.md`: `/SYS/CLASSES` in the disk table. Correct the planned item on desktop classes.
  - `docs/decisions.md`: under GUI, *Classes are text files, not a settings registry (owner)*, with what is stored, what is not, and why it is read once.
- [ ] **Step 10: Commit.** `git commit -m "Serve the GUI's class registry from text files"`

### Task 5: Measure the scan

**Files:**
- Modify: `tests/integration/gui/class_probe.c`, `make/gui.mk`
- Create: `tests/gui/class_bench.py`
- Modify: `archive/research/perf-log.md`

**Interfaces:**
- Consumes: the probe's `fill` verb and `gui_class_rescan`.
- Produces: `make bench-classes`, in no test target.

- [ ] **Step 1: Add the verb `time`.** It prints `EDGES n` for one `gui_class_rescan` and `EDGES n` for one `gui_class_find`, from `TimeEdges`.
- [ ] **Step 2: Write `class_bench.py`.** On `--graphics v2` it reports both for the 21 shipped classes and for 64, in edges and in milliseconds at 16 MHz. It always exits 0.
- [ ] **Step 3: Run it alone on an idle host:** `make bench-classes`. Expected: four figures.
- [ ] **Step 4: Log the result** in `perf-log.md` with the date and commit. If the scan of 21 classes takes more than 250 ms, say so to the owner. Do not add a cache in this project.
- [ ] **Step 5: Run `make test-all`.** Expected: all pass.
- [ ] **Step 6: Commit.** `git commit -m "Measure the class registry's scan"`

## Left for later projects

- `kit_create` finding a class through the registry, and the module itself: project 2.
- `.OBJ` files and suffixes that use `ClassFind`, and listing desktop objects: project 3. Until then the desktop keeps its fixed classes, and the shipped files for them only appear in lists.
- Starting and listing servers, and the `persist`, `actions` and `data` tables: projects 4 and 5, with the first class that needs each. Defining them now would fix their shape before anything uses it.
