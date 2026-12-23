<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# The object server

**Status: approved by the owner on 23 December 2026, revised the same day and approved again.** Projects 1 and 1b are built; nothing else is. This is a design to plan from. Project 1 followed its [plan](object-server-plan-1.md), which put the registry in the GUI, and project 1b followed [its own](object-server-plan-1b.md), which moved it to `/BIN/OBJSERV`. The current system is described in [software/libraries.md](software/libraries.md#libkit) and [libgui-v1](../spec/abi/libgui-v1.md). Each project below updates those pages and [decisions.md](decisions.md) when it lands.

Items marked *(call)* were filled in by the author of this document. The owner approved both versions with their calls in them, without ruling on each.

The revision makes two changes, both suggested by the owner:

- The object server is its own program, not part of the GUI. This changes [Intent](#intent), [Finding a class](#finding-a-class) and [Out-of-process servers](#out-of-process-servers), and adds [The object server program](#the-object-server-program) and project 1b.
- The Lisp Listener loads in the background. This adds [The background Listener](#the-background-listener) and project 6.

## Intent

ÆVUM gets a COM-like object server, and LIBKIT is the first set of objects it serves to applications. Embedding and rich copy and paste then follow from every program sharing one object model.

The object server is a system of its own. The GUI is the compositor, and it uses the object server as any program does. The object system is then the same from the command line, with or without a desktop.

LIBKIT objects have the right shape, a pointer to a table of functions, but each application links its own copy at build time. When this was written the GUI only answered `GUI_CLASSES` with 14 fixed names. Since project 1 it reads its classes from files and can list and find them, but no code is served yet. The desktop's own objects (`.OBJ` files) are a separate system whose classes have no code.

## Goals

1. An application asks for an object by class name and does not know where its code lives.
2. Any object can be asked which interfaces it supports.
3. Any program, with or without a desktop, can list the classes and the running object processes. The GUI can list the desktop's objects.
4. LIBKIT is served: loaded into the application when first used, not linked into it.
5. A desktop object is the saved form of an object, and its class comes from the same registry.
6. An object from one program can be embedded in another and edited in place.
7. Copy and paste can carry an object, not only its data.
8. The Listener is ready, or already loading, when a person opens it.

## Non-goals

- Linked paste. An embedded object is a copy. Desktop shadows are a basis for links later.
- Sharing one copy of module code between processes. It can follow without changing an interface.
- Inheritance between classes, reference counting, or class identifiers other than names.
- Per-user classes, network objects, or a security boundary between a module and the program that loads it.
- A clipboard or windows without the GUI. A program without a desktop can use `persist`, `actions` and `data`, but `view` needs a window.
- A shell command that opens a file through its class. The registry makes one possible later.
- A shorter Lisp start. Project 6 hides the wait and does not remove it.
- Compatibility with binaries built against `KIT_OBJECT_V1`. CREATE, TERM and the probes are rebuilt.

## Anti-goals

The work fails, even if it runs, if any of these happen:

- A setting, preference or piece of program state is stored in the registry.
- A class lookup searches the disk.
- A hung or crashed object process stops the desktop or the application that uses it.
- The desktop waits for the object server, or does not start without it.
- A button or a list costs a message for each hover, press or redraw.
- Adding a document class needs a change to the GUI's source.
- A document that embeds an object cannot be opened or displayed because the object's program is missing.

## Approaches

| Approach | Trade-off | Outcome |
| --- | --- | --- |
| Every object runs in the GUI process | One copy of the code. Each event and redraw is a message, and a fault in one class ends the desktop | Rejected |
| In-process and out-of-process servers behind one interface, private module copy per application | Real activation and one LIBKIT to update. Uses as much RAM as static linking does | **Chosen** |
| The same, with module code pages shared between processes | Saves RAM. Needs executable shared mappings and per-process data in the kernel | Later |

The second is how COM works on Windows: an in-process server is a DLL loaded into the caller, and a local server is another process reached through a stand-in.

Where the object server itself runs was decided in the revision:

| Approach | Trade-off | Outcome |
| --- | --- | --- |
| In the GUI | Already built. The shell image and programs without a desktop have no object system | Replaced |
| Its own program, started by the kernel at boot | Always there, and restarted when it ends. Needs the kernel to supervise two programs | **Chosen** *(call)* |
| Its own program, started on first use | No kernel change. The first caller pays for the start, two callers can race, and nobody restarts it | Rejected |
| No server: each program reads the files itself | Simplest. Every program pays for the scan, and nothing can list or track running object processes | Rejected |

For the registry, one binary database was rejected because it is opaque and invites unrelated settings. JSON was rejected because the data is flat and the system already uses `KEY=value` lines. *(call)*

## The registry

The registry is a folder of text files, `/SYS/CLASSES/NAME.CLS`, one for each class. It describes classes and nothing else.

```text
CLASS=sprite
VERSION=1
NAME=Sprite
ICON=paint
SERVER=process
CODE=/BIN/PIXEL
INTERFACES=persist,actions,data,view
FILES=.SPR,.PX
```

| Key | Meaning |
| --- | --- |
| `CLASS` | The class name, 1 to 15 printable ASCII bytes without spaces, commas or `/`. Case sensitive, as today |
| `VERSION` | The class's version, a decimal number from 1 |
| `NAME`, `ICON` | What a person sees. `ICON` is a theme icon name. Both are optional for `SERVER=app` |
| `SERVER` | Where the code runs: see the next table |
| `CODE` | Absolute path of the module or program. Absent for `SERVER=desktop` |
| `INTERFACES` | What the class claims to support. A hint for lists and menus: the object's own answer is final |
| `FILES` | Optional. File suffixes whose files are objects of this class |
| `RUN` | For `SERVER=program` only: `console` starts it in a terminal pane, as EMACS needs, and `window` starts it to open its own window. The default is `window` *(call)* |

| `SERVER` | Runs | Example |
| --- | --- | --- |
| `app` | In a module loaded into the calling program | `Button`, `Tree` |
| `process` | In its own program, which speaks the object protocol | `sprite` once PIXEL is converted |
| `program` | An ordinary program started with the object's target as its argument. It cannot be embedded | `document` through EMACS |
| `desktop` | Built into the GUI | `folder`, `shadow`, `program`, `console`, `listener` |

Rules:

- A file is at most 512 bytes, one disk sector. Lines are `KEY=value` in any order, and `#` starts a comment. An unknown key, a repeated key or a missing required key makes the file invalid.
- The registry holds at most 64 classes. *(call)*
- An invalid file disables only its own class. The object server prints the file's name and the problem on the system console, and the GUI shows the first problem in a bar message.
- If two files claim one `CLASS`, both are disabled, as duplicate desktop IDs are. If two classes claim one suffix, the first in file-name order gets it and the object server reports it. *(call)*
- A `SERVER=app` module must be under `/SYS`. *(call)*
- Installing a class is copying its files in. Removing it is deleting its `.CLS` file. Nothing at run time writes to the folder.

The object server reads the folder once at start and keeps the result in memory. All lookups and lists come from memory. It rescans on request, and refreshing the desktop (`desktop` in the Run box) makes that request. Existing objects keep the class they were made with. If the folder is missing, the server runs with no classes and says so.

A cache file may be added if a bench shows that the scan is slow. It must be safe to delete, and the text files stay the truth.

## The object server program

The object server is `/BIN/OBJSERV`, with one port, `objects.v1`. *(call on both names)* It holds the registry, starts object processes for applications and knows which ones run. It draws nothing, has no window and does not use the GUI. It runs no class's code: modules load into the program that asks, as before.

**Start.** `/SYS/BOOT.CFG` gets a line, `SERVICE=/BIN/OBJSERV`. The kernel starts that program just before the session and restarts it by the session's rules: a pause after a quick end, and no more tries after five in a row, with a line on the console. *(call)*

- The session starts without waiting for it.
- It never becomes the home task of console input.
- Supervision blocks the kernel task today, so watching two programs needs a kernel change. An image without the line, such as a demo's, has no object server.
- The desktop and shell images both get the line. It runs at interactive priority, because its callers wait for it.

**It must always answer.** An application's lookup is a `MsgSend` that waits, as calls to the GUI are now, so a stuck server would hold its callers.

- It never waits for another program.
- It answers from memory. A rescan builds a new table beside the old one, and lookups use the old one until it is complete. The rescan's own caller is answered when the new table is in use.
- Rescans and program starts read the disk, so they happen on a second thread. Only the thread that owns a port can reply on it, so the second thread hands its result to the first.
- It creates its port only after its first scan, so no caller sees a half-read registry.

**When it is missing.** If the port is not there, the client library tries again for up to 2 seconds, which covers a restart, then reports that there is no object server, with a different code from "no such class". *(call)* It waits like this once in a program, so an image without the server costs one wait and not one for each lookup. A full port (`KERR_BUSY`) is tried again within the same limit. A restarted server reads the folder again. Object processes are separate programs, so they and their callers carry on, and each announces itself again when it sees the new port.

**The GUI is a client that never waits.** It keeps its own copy of the class list in memory.

- It posts a request with a shared range at start and when the server comes back. The server fills the range and posts that it is ready. The GUI's service loop drops posts today, so it learns to take this one.
- A refresh posts a rescan. After any rescan, from the desktop or from `classes --rescan`, the server posts that the list changed and the GUI asks for it again.
- The list carries the scan's first problem, for the bar message.
- Until the first list arrives, only the desktop's built-in classes are known. Objects of other classes are shown without a badge, not as unknown, and opening one says that classes are still loading.
- If no list arrives in 5 seconds and `/SYS/BOOT.CFG` has a `SERVICE=` line, a bar message says that the object server is not running, or that it is not answering when its port is there. The desktop's built-in classes still work, and an ordinary file still opens in EMACS as a `document`, so a person can always read and repair a text file. *(call)*

**Client library.** The calls move from LIBGUI to a small library with no GUI in it, `LIBOBJ.O`, so a command-line program can use them. *(call)* LIBKIT and the GUI use the same one.

**On the command line.** `classes` lists the classes, `classes NAME` shows one, `classes --rescan` reads the folder again and `classes --running` lists object processes once project 4 exists. *(call)*

**What moves.** The parser, scan and lookup from project 1 move out of `system/gui/`. Requests 19 to 21 are removed from `gui.v1`, and their numbers are free again because they were never on `main`. The class files, records and rules do not change.

## Objects and interfaces

`KitObject` keeps its layout. `KIT_OBJECT_V2` adds one entry to the class table:

```c
/* The table of the named interface, or null when this object does not support it. */
const void *(*query)(KitObject *self, const char *interface);
```

`kit_query(object, name)` calls it. For a class with a null `query` it answers `view` and `props` when the table has those entries. Unlike COM, every interface function takes the same `KitObject *`, so an object has one address and one identity.

Every interface table starts with a `uint32_t` version. Entries may be added at the end with a higher version. An incompatible change gets a new name.

| Name | Purpose | Functions |
| --- | --- | --- |
| `view` | Lay out, draw and take events | Today's `measure`, `place`, `draw`, `event` |
| `props` | Numbered properties | Today's `get`, `set` |
| `persist` | Turn the object into bytes and back | `load(self, data, bytes)`, `save(self, out, capacity)`, `dirty(self)` |
| `actions` | Verbs a person can choose | `list(self, out, capacity)`, `invoke(self, verb)` |
| `data` | Representations for the clipboard | `formats(self, out, capacity)`, `read(self, type, out, capacity)` |

- `save` and `read` return the byte count, and a null `out` asks for the count, as `gui_clip_read` does. An object's saved form is at most 1 MiB. *(call)*
- `actions` lists records of a 15-byte verb, a label and flags. `open` and `edit` are the common verbs, and the first one listed is the default.
- The exact C names, records and property numbers are the builder's. HolyC32 programs use the same header.

**Lifetime.** The creator owns an object and destroys it, and a container destroys its children, as today. There is no reference counting, because an embedded or pasted object is always a separate copy.

**Typed helpers.** Functions such as `kit_stack_add` stay. Every helper that casts its object must first check the class, as `kit_stack_add` does. `kit_list_add`, `kit_tree_add` and the others that do not are fixed in project 1.

## Finding a class

`kit_create(name, …)` looks in this order:

1. Classes that the program registered with `kit_register`. These stay private to it, as CREATE's `CodeView` is.
2. Classes of modules already loaded in this program.
3. The object server's registry. An `app` class loads its module and creates the object. A `process` class returns a stand-in for a remote object. Other kinds return null.

A program must not register a name that LIBKIT serves. `kit_register` refuses it, as it refuses a duplicate today.

New requests, with numbers and records settled by the builder:

| Port | Request | Answer |
| --- | --- | --- |
| `objects.v1` | Class list | Every class with everything its file says. |
| `objects.v1` | Class find | The same record for one class |
| `objects.v1` | Rescan | Reads the folder again |
| `objects.v1` | Process start | Starts the program of a `process` class for the caller, and answers at once with a ticket |
| `objects.v1` | Process ready, process list | A started process gives its ticket, class and port, and the object server posts the port to the caller. The list shows running object processes |
| `desktop.v1`, in the GUI | List | The desktop catalogue, one page at a time. Today it can only find an object by ID |

## In-process servers: modules

A module is an ELF library object, as `ld --library` makes. LIBKIT becomes `/SYS/LIB/LIBKIT.MOD`, and its 14 classes each get a `.CLS` file that names it.

**The kernel loads it.** A new export loads a library object into the calling protected process. It relocates the object, maps `.text` executable and read-only and `.data` and `.bss` writable and not executable, and returns the module's entry. The kernel stays the only runtime linker. This changes the rule that code is linked only when a program starts, so it needs a decision entry and a new kernel ABI version. The existing `PagesTakeCode` is not enough by itself, because the linker and its checks are in the kernel.

**Names a module needs.** A module's undefined names resolve to kernel exports first, then to a list of names and addresses that the caller supplies. That list gives LIBKIT the program's own C library and LIBGUI, so both sides share one heap. A name found in neither fails the load with `KERR_UNRESOLVED` and changes nothing.

**Only LIBKIT is a module in this design.** Its import list is private to the import library. Modules from other authors would make that list a public ABI, which is a later decision. *(call)*

**`LIBKIT.O` becomes an import library.** It keeps every public name. Each is a small stub that calls through a table filled when the module loads, on the first call. It also holds the import list and the class finder. CREATE and TERM keep their source and are linked again. A program compiled on the machine can then use LIBKIT, so the disk also gets `LIBKIT.O`, `kit.h` and `kit_window.h`.

- The import library and the module carry an interface number. A module older than the program needs is refused with a clear message, never called.
- A module loads once in a process, is shared by its threads and stays until the process ends. There is no unload. *(call)*
- If the object server cannot be reached, LIBKIT's own classes load from `/SYS/LIB/LIBKIT.MOD` directly, so the canvas tests still run without a desktop. *(call)*
- A fault in a module ends the program that loaded it, as a fault in linked code does.

## Desktop objects

A `.OBJ` file keeps its format. `CLASS` now names a registry class instead of one of seven fixed names, and an ordinary file's class comes from `FILES`. A file that no class claims is a `document`.

| Class today | Becomes |
| --- | --- |
| `program`, `console`, `listener`, `folder`, `shadow` | `SERVER=desktop`, with today's behaviour |
| `document` | `SERVER=program`, `RUN=console`, `CODE=/BIN/EMACS` |
| `sprite` | `SERVER=program`, `RUN=window`, `CODE=/BIN/PIXEL`, then `process` in project 4 |

Opening an object goes in this order:

1. Resolve shadows and check the target, as today.
2. If a live `desk.<class>` port exists, post to it. Lisp handlers keep working.
3. Otherwise act on the class's server kind. For `process`, the GUI starts the program with the path, and it opens its own window, as PIXEL does today. This is an ordinary program start and does not involve the object server. The **program** reads the file, never the GUI.

An object of an unknown class is shown with the `!` badge and the message `Unknown class NAME`. It is not malformed, and works once the class is installed. The right-click inspector lists the class's actions beside today's. For a class that is not running these come from a fixed `open`, and `edit` if the class has `actions`. *(call)*

## Out-of-process servers

An object process is a program that links a small server library, creates its real object in its own process and answers messages about it. In this section and the next, "server" means such a process, and "the object server" is always the program `/BIN/OBJSERV`. The caller holds a **stand-in**: an ordinary `KitObject` whose table turns calls into messages. PIXEL is the first.

**Never wait without a limit.** `MsgSend` with a reply has no timeout, so a hung server would hang its caller.

- The GUI only posts to a server. It never makes a call that waits for one.
- A stand-in posts its request and polls for the answer. It never blocks its window's loop. A window's port accepts only the GUI's messages today, so either LIBGUI learns to pass others on, which is preferred, or a caller needs a second port.
- After 2 seconds without an answer the object is **waiting**: it is drawn greyed, and the person can go on waiting or end the edit. A late answer brings it back. Nothing is discarded by the clock alone. *(call)*
- `KERR_BUSY` means that the server's port is full, so the stand-in tries again. Only `KERR_NOT_FOUND`, a closed port, means that the server is gone.
- Starting a program has its own limit of 10 seconds, because it reads the disk. *(call)*
- The object server only posts to a server, as the GUI does.
- A server may call the GUI or the object server, because neither waits for it.

**Who starts a server.** Only the object server starts one for a caller, so two callers cannot race and one place can list what runs. After the start, the caller and the server talk directly. A program that the GUI or a person starts in its own window is not a server and is not in the list.

**One process for each open object.** Each window and each embedded edit gets its own PIXEL, as each open does today. A crash loses one drawing, and LIBGUI's rule of one window for each task stands. *(call)*

**Handles.** An object is a number that its server issues, valid with the caller's port. No pointer crosses. Payloads over 48 bytes travel in a shared range.

**End of life.** The server drops a caller's objects when the caller's port is gone, checked at least once a second as the GUI checks its clients. A server started for a caller exits when its object is destroyed or the caller is gone.

**System limits.** The kernel has 20 ports of 8 messages, and 32 shared buffers, for everything. The GUI already uses two ports, the object server one, and each window uses one port and one buffer or more. So:

- A server uses one port, and only while its object is active.
- A document has at most one object active for editing. The others are drawn from their saved picture and need no server.
- A waiting Listener uses one port (project 6).
- The plan for project 4 counts ports and buffers for a full desktop and proposes a larger kernel limit if they do not fit.

**Drawing.** An active object's server draws into a shared 8-bit image the size of its area. The stand-in copies the damaged part into its canvas. Colours are theme roles or session palette indices, as in any window. Pointer, key and focus events that the stand-in receives are posted to the server with coordinates relative to the object.

## Embedding

An embedded object is stored in the host's document as one record:

| Part | Content |
| --- | --- |
| Header | Magic `OBJ1`, record version, class name, class version, sizes of the parts |
| Data | What `persist.save` returned |
| Picture | A `PXL8` image of how it last looked |

The picture means that a document always displays, even when the class is not installed. Such an object is kept unchanged and cannot be edited.

Double-click makes the object active: the host creates a stand-in, calls `persist.load` and gives it the area. A press outside ends it, and so does Escape when the editor has no use for the key: the host calls `persist.save`, takes a new picture and destroys the stand-in.

While an object is active and `dirty`, the host also saves a checkpoint in memory every 5 seconds. *(call)* If the server dies, the host keeps the last checkpoint and says how old it is.

**First case: PIXEL in CREATE.** Double-click on a sprite bank in CREATE's Sprites document edits it in place with PIXEL. CREATE's project format does not change. The bank is converted to and from PIXEL's sprite form by the rules that Import Sprite uses today, and CREATE draws the bank itself instead of storing a picture. A sprite whose size the bank cannot hold is refused, as an import is. The game build and carts are unaffected.

- **Layers.** A bank is one flat plane. An edit starts with the bank on one layer, and layers added during it are flattened when it ends, hidden ones left out, as an import does. Layered work stays in its `.SPR` file. PIXEL says this when a second layer is added to an embedded sprite. *(call)*
- **Empty bank.** Editing one starts with a blank frame at the bank's side, or 16 when it has none. *(call)*

**PIXEL has a compact editor for use in place (owner, 23 December 2026).** PIXEL is a fixed 488 by 504 layout, and CREATE's window can be as small as 640 by 400 with its tree, tabs and Output pane inside that. The full editor does not fit, so PIXEL gets a second, resizable layout:

- It shows the canvas, basic tools, palette and frames inside CREATE.
- *Open in Pixel* edits the same bank in a full PIXEL window, and saving there updates CREATE. The place in CREATE shows that the bank is open elsewhere until that window closes.
- The plan for project 5 sets the smallest area it works in and shows the layout to the owner before it is built.

Opening only the full window was the other choice. It is less work, but nothing would be edited in place.

PIXEL keeps working as an ordinary windowed program. Its editor becomes an object that both its own window and the server use.

## Rich copy and paste

A clipboard item may include a new format, `OBJ1` (`0x4F424A31`), holding the record above. The GUI still never interprets clipboard data.

- A program that copies an object publishes `OBJ1` first, then its plain formats, such as `PXL8` and `TEXT`. Programs that know only those are unaffected.
- A program that pastes takes the first format it can use. One that accepts objects embeds the copy, and others take the plain data.
- The item is a snapshot, so paste works after the source program has ended.
- The existing limits of four formats and 2 MiB for an item stay.

First case: copy a sprite in PIXEL and paste it into a selected bank in CREATE.

## The background Listener

This does not depend on the object server. It is here because it is the same kind of change: a slow part of the system that starts early, runs by itself and is there when needed.

**Today.** Opening the Listener starts `/BIN/TERM` with `lisp --desktop` in it. That loads the prelude, the compiler, its libraries and the desktop library before the first prompt. Each opening starts a new one, and closing it loses the person's definitions and handlers. One run of each on the emulated V2 desktop, in machine time:

| Start | Time to the prompt |
| --- | --- |
| `lisp --desktop` | 10.2 s |
| Plain `lisp` | 8.5 s |
| Plain `lisp` from a saved world | 12.1 s |

A saved world is no way out: it was slower, for a reason not yet known, and a `--desktop` world refuses to save. A loaded Listener holds about 1.3 MiB, without its TERM, and about 23 MiB stayed free.

**Behaviour.**

- Once the desktop is up, the GUI starts one Listener with no window. The GUI starts it, not the kernel, because it needs the desktop.
- Opening the Listener shows its window at once: ready, or with its loading text if it is still loading.
- Opening it again brings the same window to the front, as Logo does. `lisp --desktop` in a shell still starts a separate one. *(call)*
- Closing the window hides it. Definitions and `desktop-open` handlers stay.
- Ctrl+C at the prompt clears the line. Today it quits Lisp as `:quit` does, which would throw away a Listener that is meant to last. *(call)*
- `:quit` ends it and closes the window, and a new one loads in the background. This is also the way back from a broken `desktop-open` handler, which closing the window no longer clears. *(call)*
- If it crashes, an open window shows the exit code, as TERM does now, and a new one loads. After five quick ends in a row the GUI stops trying, and opening the Listener then starts one as today. *(call)*
- The inspector's *Listen* types its form into this Listener. The form must not join a line that the person has half typed.
- It is not started with less than 4 MiB free, or with `TERM=OFF` or `LISTENER=OFF` in `/SYS/BOOT.CFG`. Opening it then works as today. *(call)*

**How.**

- TERM gets a start without a window, and can close and reopen its window while its program runs. TERM keeps the console, so console ownership in the kernel does not change. While hidden it holds no window or shared buffer, but it needs one port on which the GUI asks it to show. *(call)*
- It loads at background priority, so it never takes the processor from a program in use. The priority is strict, so a busy program could hold it back for good. It rises to interactive priority when loading ends or when its window is opened, whichever is first. No kernel call changes a running task's priority, so this needs one, and a kernel ABI version.
- **The file system lock must be fixed first.** One lock covers all file calls. If a busy program stops a background task that holds it, every file call in the system waits, the GUI's too. The kernel must raise the holder to its highest waiter's priority until it lets go. Any background job can cause this today, so the fix is worth having alone.
- Other programs still share the disk with the load. The plan measures the delay before the preload is turned on by default.
- **Nothing is left behind.** A TERM learns that the GUI has gone from its window, and the GUI cleans up a dead TERM's program through its pane. A hidden Listener has neither. The hidden TERM therefore watches for the GUI and ends its Lisp when it goes, and the GUI remembers the Listener's tasks and ends Lisp if TERM dies. Otherwise an old Lisp keeps the `desk.<class>` ports and the new one cannot take them.

## Order of work

Each project gets its own plan, lands alone and leaves the desktop working.

| Project | Delivers | Done when |
| --- | --- | --- |
| 1. Interfaces and registry | `query`, helper checks, `.CLS` files, class list and find | A test lists the classes from the files. A bad file disables one class. LIBKIT is still linked statically |
| 1b. Separate object server | `/BIN/OBJSERV`, the `SERVICE=` line on both images, `LIBOBJ.O`, the `classes` command, the GUI as a client | `classes` gives the same list on the shell image and the desktop. Killing the server leaves the desktop working, and it comes back |
| 2. Modules | The kernel load call, `LIBKIT.MOD`, the import library | CREATE and TERM run on the served LIBKIT. Replacing the module changes both without linking them again |
| 3. Desktop classes | `.OBJ` and suffixes through the registry, desktop list | A new `program` class added as one file opens its files, with no GUI change |
| 4. Object processes | The server library, stand-ins, PIXEL as a server | Killing or stopping PIXEL in mid-edit leaves the desktop and the host working |
| 5. Embedding and paste | The `OBJ1` record, PIXEL's compact editor inside CREATE, object paste | A sprite is edited in place, saved, reopened, and pasted after PIXEL has ended |
| 6. Background Listener | TERM without a window, the priority call, the file system lock fix, the preload | After the load, opening the Listener shows a prompt at once. A definition survives closing and opening it |

Project 1b lands together with project 1, so that `main` never has the class requests on the GUI's port. Project 3 needs only 1b, so it can come before project 2. Project 6 needs none of the others and can come at any time after 1b. *(call)*

**For project 3 to settle: the personal Logo desktop.** `make run-logo-gui` starts a child's own disk through [logo-session.sh](../tools/logo-session.sh), which rewrites `/SYS/BOOT.CFG` on each start without a `SERVICE=` line. That desktop so has no object server and no class list. The line is left out on purpose: the script also opens personal disks made before `/BIN/OBJSERV` existed, where the kernel would try to start a missing program. Until project 3 only the `classes` command misses the server there. Once objects and suffixes go through the registry, the desktop needs it too, so project 3 must decide how an existing personal disk gets the program and its class files, and only then add the line.

## Testing and measurement

- Behaviour is tested in the guest beside the existing GUI and LIBKIT suites. Faults to cover: bad and duplicate class files, a missing module, an unresolved name, an old module, a dead or hung object process, an object server that is missing, killed or late, and a Listener whose TERM or GUI is killed while it is hidden.
- Kernel tests cover the loader: a write to module text and a fetch from module data must end the program, and a failed load must release everything.
- Benches, never tests, measure the registry scan at start, the desktop's start time with the object server and with the background Listener, file reads by another program while the Listener loads, RAM for the object server and the waiting Listener, the first `kit_create`, CREATE's start time, RAM for each program against static linking, and event-to-screen time for an embedded object. Results go in [perf-log.md](../archive/research/perf-log.md).
- The target is `--graphics v2`.

## Left to the builder

- Names, request numbers, record layouts and file boundaries, within the [coding standard](coding-standard.md).
- The form of the stubs and the import list, and whether the build generates them from `LIBKIT_NAMES` in [make/kit.mk](../make/kit.mk).
- How a module load is checked against [c-calling-v7](../spec/abi/c-calling-v7.md) for calls that cross the boundary.
- How a stand-in's polling fits into `kit_window_step`.
