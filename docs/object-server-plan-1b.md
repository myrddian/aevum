<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Separate Object Server Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The class registry is served by its own program, `/BIN/OBJSERV`, on the shell image and the desktop alike, and the GUI is one of its clients.

**Architecture:** The kernel starts and supervises a second program, named by `SERVICE=` in `/SYS/BOOT.CFG`. OBJSERV takes over the GUI's parser, scan and lookup and answers on the port `objects.v1`. LIBOBJ wraps its requests for programs. The GUI only posts to it and keeps its own copy of the list.

**Tech Stack:** C17 for the kernel, HolyC32 for OBJSERV and the GUI, C99 for LIBOBJ and probes through `aevumcc --isa=7`, Python and shell tests through `aevum-mcp`, GNU Make.

**Spec:** [object-server-design.md](object-server-design.md), [The object server program](object-server-design.md#the-object-server-program) and project 1b of its [order of work](object-server-design.md#order-of-work).

## Global Constraints

- The program is `/BIN/OBJSERV`, its port `objects.v1`, its library `LIBOBJ.O` and its command `classes`.
- OBJSERV never waits for another program. It draws nothing and does not use the GUI.
- It creates its port only after its first scan. A rescan builds a new table beside the old one, and lookups use the old one until it is complete.
- The GUI never calls OBJSERV with a reply. It only posts.
- A LIBOBJ caller waits at most 2 seconds for a missing server or a full port, and at most once in a program for a missing one.
- "No object server" and "no such class" are different results.
- The class files, their rules and their limits (512 bytes, 64 classes) do not change.
- The session starts without waiting for the service, and the service is never the home task of console input.
- Follow [coding-standard.md](coding-standard.md): 450 lines a file, 100 a function, 120 columns. Copy the licence header and SPDX footer of a neighbouring file: LGPL for LIBOBJ and its headers, GPL elsewhere.
- Timing is measured in `make bench-*` targets, never in a test.
- `make -j8 test` passes before every commit, and `make -j8 test-desktop` too when desktop code changed. Run them with `/usr/bin` first on `PATH`: Anaconda's `jq` fails `test-mcp`. Run `make -k -j8 test-all` once, in the last task.

## Review Focus

1. An image with no `SERVICE=` line, such as a demo's or a person's older disk, boots as before with no message, and the desktop shows no complaint. (Tasks 2 and 5)
2. OBJSERV is killed while a program is waiting for its answer: the program gets the answer from the restarted server. (Task 3)
3. A file is corrected and `classes --rescan` is run in a shell on the desktop: the GUI's copy changes too. (Task 5)
4. Several programs ask for a rescan at once, or one asks while a scan is running: each is answered from a scan that began after it asked. (Task 3)
5. A program that asked for a rescan is killed before the answer: OBJSERV goes on serving. (Task 3)

## Files

| File | Change | Responsibility |
| --- | --- | --- |
| `kernel/session.c`, `shell.c`, `kernel.h` | Modify | Read `SERVICE=` and supervise that program from a second kernel task |
| `system/objserv/class_file.HC`, `class_scan.HC` | Move from `system/gui/` | Parse one file; scan the folder into a table |
| `system/objserv/rescan.HC` | Create | The scan thread and the callers waiting for it |
| `system/objserv/watch.HC` | Create | Programs told when the list changes |
| `system/objserv/objserv.HC` | Create | Start, port, request loop |
| `compiler/runtime/include/aevum_object.h` | Replaces `aevum_class.h` | Class record, limits and LIBOBJ's calls |
| `system/libobj/protocol.h`, `libobj.c` | Create, moved from `system/libgui/classes.c` | Requests and their client calls |
| `make/objserv.mk` | Create | OBJSERV, LIBOBJ and their tests |
| `system/tools/classes.HC`, `system/help/CLASSES.TXT` | Create | The command |
| `system/gui/registry.HC` | Rewrite | The GUI's copy of the list and its posts |
| `spec/abi/objects-v1.md` | Create | Class files and the `objects.v1` protocol |
| `tests/integration/objserv.py`, `class_probe.c` | Create, move | The server on the shell image |
| `tests/integration/gui/classes.py` | Modify | The desktop as a client |

---

### Task 1: Bring in main

**Files:** none by hand, except conflicts.

- [ ] **Step 1: Merge.** `git fetch origin main && git merge origin/main`. The branch and main both changed `system/gui/` and `make/gui.mk`. Keep both sides.
- [ ] **Step 2: Test.** `make -j8 test` and `make -j8 test-desktop`. Expected: both exit 0. A failure here is fixed in this task, before anything else is built on it.
- [ ] **Step 3: Commit** the merge.

### Task 2: The kernel supervises a service

**Files:**
- Modify: `kernel/session.c`, `kernel/shell.c`, `kernel/kernel.h`
- Modify: `spec/abi/kernel-v1.md` (Session), `docs/software/boot-and-kernel.md`
- Test: `tests/integration/kernel/boot_config.sh`

**Interfaces:**
- Produces: `/SYS/BOOT.CFG` line `SERVICE=<path>`, read by the rules of `SESSION=`: the first such line in the first 512 bytes, a path of 1 to 255 bytes.
- `int32_t kernel_supervise(const char *path, uint32_t full_tries, bool session)`. With `session` false it does not call `input_set_home`, and waits with `TaskWait` instead of `task_wait_session`, because only the kernel task may serve the workspace.

- [ ] **Step 1: Write the failing tests** in `boot_config.sh`, with its `image`, `start` and `expect` helpers. The service prints from another task, so check that each line is present, not its place among the session's lines:
  - `service`: `SERVICE=/BIN/TST/HELLO\nSESSION=/BIN/SHELL\n` shows `HELLO from HolyC32` five times and `service: /BIN/TST/HELLO quit within a second 5 times`, and the shell then answers `help`.
  - `noservice`: `SERVICE=/BIN/NOPE\nSESSION=/BIN/SHELL\n` shows `service: no /BIN/NOPE` and the shell's greeting.
  - `badservice`: `SERVICE=/README.TXT\nSESSION=/BIN/SHELL\n` shows `service: /README.TXT did not start, error -9` and the greeting.
  - `emptyservice`: `SERVICE=\nSESSION=/BIN/SHELL\n` shows no line that begins `service:`.
  - `input`: `SERVICE=/BIN/TST/ECHO\nSESSION=/BIN/SHELL\n`, then the keys `help\n`: the shell prints `Commands:` and no line begins `ECHO got`.
- [ ] **Step 2: See them fail.** Run `sh tests/integration/kernel/boot_config.sh` with the four arguments that `kernel_slow.sh:30` gives it. Expected: FAIL at `service`.
- [ ] **Step 3: Implement.** `parse` takes the key and the destination, so one routine reads both lines. When a service is named, `kernel_run_session` spawns `static void run_service(void)` with `task_spawn(&run_service, "service", TASK_SYSTEM, 0)` just before it supervises the session. `run_service` calls `kernel_supervise(service, SUPERVISE_QUICK_ENDS, false)`, prints the one line that says why it stopped, in the forms tested above, and returns. If the task cannot be made, print `service: did not start, error <code>`.
- [ ] **Step 4: See them pass**, then run `make -j8 test`. Tests that assume a task id are not affected yet, because no image has the line.
- [ ] **Step 5: Document.** Kernel v1's Session section gets the line, its messages and the two rules: the session does not wait for the service, and the service never gets console input. No export changes, so there is no new kernel ABI version.
- [ ] **Step 6: Commit:** `Supervise a service program beside the session`.

### Task 3: OBJSERV and LIBOBJ

**Files:**
- Move: `system/gui/class_file.HC` and `class_scan.HC` to `system/objserv/`; `system/libgui/classes.c` to `system/libobj/libobj.c`; `tests/integration/gui/class_probe.c` and `class_file_test.c` to `tests/integration/objserv/`
- Create: `system/objserv/objserv.HC`, `rescan.HC`, `watch.HC`, `system/libobj/protocol.h`, `compiler/runtime/include/aevum_object.h`, `make/objserv.mk`, `spec/abi/objects-v1.md`, `system/help/OBJSERV.TXT`, `tests/integration/objserv.py`
- Delete: `compiler/runtime/include/aevum_class.h`, `system/gui/registry.HC`
- Modify: `system/gui/gui.HC`, `service.HC`, `commands.HC`, `gui.h`; `system/libgui/protocol.h`; `aevum_gui.h`; `make/gui.mk`; `make/kit.mk`; `Makefile`; `system/BOOT.CFG`; `tests/integration/gui/menu_probe.c`, `classes.py`; `spec/abi/libgui-v1.md`; `spec/README.md`

**Interfaces:**
- Consumes: `SERVICE=` from task 2.
- Produces, in `aevum_object.h`. The record is today's `GuiClassInfo` renamed, with the same 268 bytes. `GUI_SERVER_*` and `GUI_RUN_*` become `OBJ_SERVER_*` and `OBJ_RUN_*`:

```c
#define OBJ_CLASSES_MAX 64
#define OBJ_CLASS_FILE_MAX 512
#define OBJ_NO_SERVER (-100) /* no object server answered; no kernel call returns this */

int32_t obj_class_list(ObjClassInfo *out, int32_t capacity); /* as gui_class_list */
int32_t obj_class_find(const char *name, ObjClassInfo *out); /* 0, KERR_NOT_FOUND or OBJ_NO_SERVER */
int32_t obj_class_rescan(void);                              /* the new count */
```

- Produces, in `system/libobj/protocol.h`:

```c
#define OBJ_SERVICE "objects.v1"
#define OBJ_CLASS_LIST 1u   /* KSharedRange of OBJ_CLASSES_MAX records. The reply's type is the count */
#define OBJ_CLASS_FIND 2u   /* ObjClassFind. Fills one record. 0 or KERR_NOT_FOUND */
#define OBJ_CLASS_RESCAN 3u /* Empty. A call is answered with the new count. A post is not answered */
#define OBJ_CLASS_WATCH 4u  /* A post only: ObjClassWatch */

/* Posted to a watcher's port. */
#define OBJ_EVENT_TABLE 101u   /* int32_t handle: the range of a watch request is filled */
#define OBJ_EVENT_CHANGED 102u /* Empty: a rescan is complete. Post a new watch request to read it */

typedef struct ObjClassWatch {
    KSharedRange out; /* exactly one ObjClassTable */
    int32_t port;     /* where events go, from now until the port closes */
} ObjClassWatch;

typedef struct ObjClassTable {
    uint32_t generation; /* 1 after the first scan, one more after each rescan */
    uint32_t count;
    char problem[64];    /* the scan's first problem, or empty */
    ObjClassInfo classes[OBJ_CLASSES_MAX];
} ObjClassTable;
```

- [ ] **Step 1: Write the failing test,** `tests/integration/objserv.py`, target `test-objserv` in `make/objserv.mk`, added to `test`. It boots copies of `build/shell.img` and types into the shell. The probe keeps its verbs over LIBOBJ and gains: `kill` (ends the task named `OBJSERV`, prints `KILLED`), `during` (posts a rescan, then lists at once and prints `COUNT n`), `absent` (two finds of `sprite`, printing each result and whether it took over 1,000 ms) and `orphan` (starts a copy of itself that calls rescan, kills it at once, prints `ORPHANED`). Checks:
  - `list` gives 21 classes and `sprite` has `.SPR,.PX`; `find sprite` gives `FOUND sprite /BIN/PIXEL`; `find Sprite` gives `FIND -1`.
  - The broken-file fixtures and `ERRORS` of `classes.py` move here. The log prefix becomes `OBJSERV class error`.
  - `refuse`: a list of the wrong size, a find with an unterminated name, a rescan with a payload and request 99 all answer `KERR_INVALID`.
  - `add late LATE.CLS`, then `during` gives the old count; a later `rescan` gives one more, and `find late` succeeds.
  - Two `rescan &` in a row and one in the foreground all print the new count.
  - `orphan`, then `find sprite` succeeds.
  - `kill`, then `find sprite` at once gives `FOUND`, through the retry.
  - On an image without the `SERVICE=` line, `absent` gives `FIND -100 waited`, then `FIND -100 at once`.
  - The `limit`, `empty` and `unreadable` checks of `classes.py` move here without their bar messages.
- [ ] **Step 2: See it fail:** `make test-objserv`. Expected: `/BIN/OBJSERV` is missing.
- [ ] **Step 3: Move the scan.** `static U0 ClassesScan(ObjClassTable *out)` replaces `ClassesLoad(g)`. Every helper takes the table it fills instead of `class_table` and `class_count`. The scratch text, list buffer and `twice` array stay static, because only one scan runs at a time. `CompleteLower` and `CompleteSame` become `ClassLower` and `ClassSame` in `class_scan.HC`. The problem goes in `out->problem`.
- [ ] **Step 4: Write the server.** `main` scans into one of two static tables, prints nothing when all is well, creates the port and loops on `MsgReceive`. If the port exists it prints `OBJSERV: objects.v1 is taken` and ends. In `rescan.HC`:
  - `static I32 RescanAsk(U32 token)` starts a thread with `TaskSpawnFn(&RescanRun, "scan", TASK_INTERACTIVE, 0)`, or notes that another scan is due when one is running. It holds up to 8 waiting tokens for the running scan and 8 for the next. A ninth is answered `KERR_BUSY`. A post has token 0 and holds no place.
  - The thread scans into the spare table, sets `rescan_done` and posts an empty message to the server's own port as a wake-up. A full port needs no retry, since the loop is then awake anyway. The loop tests `rescan_done` after each message.
  - `static U0 RescanFinish()` runs in the main thread: it swaps the tables, adds one to the generation, answers the tokens, tells the watchers and starts the scan that is due. Only the port's owner can reply, and an error from `MsgReply` means that the caller has gone.
  - If the thread cannot start, the caller gets that error and the old table stays.
- [ ] **Step 5: Write the watchers** in `watch.HC`: 4 places, each a port and what is still to be posted. A post that finds the port full stays due, and while any is due the loop polls and sleeps 10 ms instead of waiting. `KERR_NOT_FOUND` frees the place. A watch from a port already held reuses its place. The server copies the table into the range, closes its mapping, then posts `OBJ_EVENT_TABLE`.
- [ ] **Step 6: Write LIBOBJ.** One routine, `static int32_t exchange(KMessage *msg)`, finds the port and calls it. It retries `KERR_NOT_FOUND` from `PortFind` or `MsgSend`, and `KERR_BUSY`, every 20 ms for 2,000 ms. It then returns `OBJ_NO_SERVER` or `KERR_BUSY`. After one `OBJ_NO_SERVER` a static flag makes later calls look once without waiting, and a call that finds the server clears it. A class that is not found arrives as the reply's type, so the two cannot be confused.
- [ ] **Step 7: Take the registry out of the GUI and LIBGUI.** Remove requests 19 to 21, `gui_class_*`, both `ClassesLoad` calls and the `GUI_SCAN_BENCH` lines. `classes.py` keeps only one check for now: requests 16 and 19 to 21 sent to `gui.v1` answer `KERR_INVALID`. The menu probe lists classes through LIBOBJ. The bar's messages return in task 5.
- [ ] **Step 8: Install.** `/BIN/OBJSERV` and `/SYS/LIB/LIBOBJ.O` go on the system image, and `aevum_object.h` with the other public headers. `/SYS/HELP` has a page for each program in `/BIN`, so `OBJSERV.TXT` says what the program is and how `SERVICE=` starts it, and `INDEX.TXT` lists it. `SERVICE=/BIN/OBJSERV` is added to `system/BOOT.CFG` and to the three desktop configurations in `make/gui.mk`. Demo images do not get it. `boot_config.sh` checks the system disk's file exactly, so add the line there.
- [ ] **Step 9: See it pass:** `make test-objserv test-class-file test-gui-v2-classes`, then `make -j8 test` and `make -j8 test-desktop`. The service takes a task id before the session. A test that assumed the old number is changed to look the task up by name, never to a new number.
- [ ] **Step 10: Write the spec.** `objects-v1.md` takes the class file and request sections from `libgui-v1.md`, and adds the retry rule, the watch, the generation and the limits. `libgui-v1.md` links to it and says that requests 19 to 21 are free.
- [ ] **Step 11: Commit:** `Serve the class registry from its own program`.

### Task 4: The classes command

**Files:**
- Create: `system/tools/classes.HC`, `system/help/CLASSES.TXT`
- Modify: `Makefile` (`TOOL_NAMES`, linking `build/libobj.o` as `SHELL` links LIBGUI), `system/help/INDEX.TXT`, `docs/software/programs.md`
- Test: `tests/integration/objserv.py`

**Interfaces:**
- Consumes: LIBOBJ from task 3.
- Produces: `classes`, `classes NAME`, `classes --rescan`.

- [ ] **Step 1: Write the failing tests** on the shell image:
  - `classes` prints a line for each class in file order, `NAME SERVER CODE` in columns, with `app`, `process`, `program` or `desktop` for the server and `-` for no code, then `21 classes`.
  - `classes sprite` prints `KEY=value` lines in the order `CLASS VERSION NAME ICON SERVER RUN CODE INTERFACES FILES`, leaving out absent keys, so the output is itself a valid class file. The test feeds it to `build/class-file-test`.
  - `classes nope` prints `classes: no class nope` and exits 1.
  - `classes --rescan` prints `21 classes`. With the first problem in the folder it is still only a count, because the problem is on the system console.
  - `classes --bad` prints the usage line and exits 1.
  - Without the `SERVICE=` line, `classes` prints `classes: no object server` and exits 1.
- [ ] **Step 2: See them fail:** `make test-objserv`. Expected: the shell does not know `classes`.
- [ ] **Step 3: Implement,** following `system/tools/stat.HC` for arguments, errors and exit codes.
- [ ] **Step 4: See them pass,** then `make -j8 test`.
- [ ] **Step 5: Commit:** `Add the classes command`.

### Task 5: The GUI as a client

**Files:**
- Create: `system/gui/registry.HC`
- Modify: `system/gui/gui.HC`, `service.HC`, `commands.HC`
- Test: `tests/integration/gui/classes.py`

**Interfaces:**
- Consumes: `OBJ_CLASS_WATCH`, `OBJ_CLASS_RESCAN` and the two events.
- Produces: `static ObjClassTable registry`, whose `generation` is 0 until the first list arrives (project 3 reads it); `static U0 RegistryTurn(class GuiState *g)`, called once a second from the main loop, in the lent state too; `static U0 RegistryEvent(class GuiState *g, KMessage *msg)`; `static U0 RegistryRefresh()`, which posts a rescan.

- [ ] **Step 1: Write the failing tests.** The GUI prints `GUI classes <count> generation <n>` on its log for each list it takes. Checks on the desktop image:
  - At start the log shows `GUI classes 21 generation 1`.
  - With `BAD.CLS` on the disk the bar shows `Bad class file BAD.CLS`. A suffix taken twice, over 64 classes and a missing folder show their messages from `classes.py` as it was before task 3.
  - `desktop` in the Run box after a new file gives a log line with one more class. Wait for the line, since the answer comes later now.
  - The probe's `rescan` in a shell also gives a new log line.
  - `kill` gives a new line with `generation 1`, and the desktop opens a shell afterwards.
  - On an image whose `SERVICE=` names `/BIN/NOPE`, the bar shows `Object server not running`, and Emacs opens a text file from the desktop.
  - On an image without the line there is no message, and the log has no `GUI classes` line.
- [ ] **Step 2: See them fail:** `make test-gui-v2-classes`. Expected: no `GUI classes` line.
- [ ] **Step 3: Implement.**
  - `RegistryTurn` compares `PortFind(OBJ_SERVICE)` with the port it last asked. A new port, a changed list or a request that is due makes it post a watch with a fresh range and the GUI's own `service_port`. One request is open at a time. When the port that has it is gone, the range is closed and the request is due again. `KERR_BUSY` leaves it due for the next turn.
  - `ServiceDrain` passes a message without a token to `RegistryEvent` and still ignores every other one-way post. An `OBJ_EVENT_TABLE` counts only when its handle is the open request's range. The GUI checks `count` against `OBJ_CLASSES_MAX` and ends every string itself, copies the table and closes the range.
  - `OBJ_EVENT_CHANGED` makes a request due and runs it in the same turn.
  - The message comes once for each outage, after 5 seconds without a list or a port, and only when `/SYS/BOOT.CFG` has a `SERVICE=` line. This refines the design, which says that an image without the line simply has no object server.
  - `CommandDesktop` calls `RegistryRefresh` where it called `ClassesLoad`.
- [ ] **Step 4: See them pass,** then `make -j8 test` and `make -j8 test-desktop`.
- [ ] **Step 5: Commit:** `Make the GUI a client of the object server`.

### Task 6: Measure, document and test everything

**Files:**
- Modify: `tests/gui/class_bench.py`, `tests/gui/scan_bench.HC`, `make/gui.mk`, `archive/research/perf-log.md`, `docs/decisions.md`, `docs/software/libraries.md`, `docs/software/programs.md`, `docs/guide/desktop.md`, `docs/object-server-design.md`, `docs/object-server-plan-1.md`

- [ ] **Step 1: Move the bench.** `make bench-classes` times OBJSERV's first scan (a build of it that logs `OBJSERV scan EDGES`), a rescan and a find, for 21 and 64 classes on the desktop image. Add the desktop's start to its first frame with and without the `SERVICE=` line, and the memory OBJSERV holds, from the page pool with and without it. Run each three times and log all three.
- [ ] **Step 2: Compare** with the entry in [perf-log](../archive/research/perf-log.md#class-registry): start scan 316 ms, rescan 176 ms. Tell the owner if the desktop starts more than 100 ms later than it did without the service.
- [ ] **Step 3: Update the documents.** The decision entry *Classes are text files* now names the object server, and a new entry records why the server is separate (owner, 23 December 2026). `libraries.md` gains LIBOBJ, `programs.md` gains OBJSERV and `classes`. The design's status says that projects 1 and 1b are built. Plan 1 gets one line that says its GUI requests were replaced by this plan.
- [ ] **Step 4: Run everything:** `make -k -j8 test-all`. Expected: exit 0.
- [ ] **Step 5: Commit:** `Measure and document the object server`.

## Left out

- Starting and listing object processes, and `classes --running`: project 4.
- `kit_create` through the registry: project 2. LIBKIT is not linked with LIBOBJ until then.
- Desktop objects that use the GUI's copy of the list, and what opening one says before the list arrives: project 3. In this project only the bar and the log use the copy.
