<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 object desktop

The first implementation lives in the V2 GUI. The [desktop object format](../../../spec/abi/libgui-v1.md#v2-desktop-objects)
defines what ships. The sections under **Proposed extensions** describe future work.

## A session you can run now

1. Start `make run-gui-v2`. The floating shell and the Shell icon have different lifetimes.
   Close the shell and the icon can still start another one.
2. Right-click **Pixel** or press F10 and enter `desktop pixel`. The inspector shows the ID
   `pixel`, class `program`, entry `PIXEL.OBJ` and executable `/BIN/PIXEL`.
3. Choose **Make shadow**. The new icon with the arrow has its own entry. Open it to run Pixel.
   Inspect it instead to see both IDs and the resolved executable.
4. Choose **Lisp Listener** in that inspector. Evaluate the following in the new native REPL.

```lisp
*object*
(car *object*)
(read-text-file (car (cdr (cdr *object*))))
```

On a fresh disk the last expression reads `/HOME/USER/DESKTOP/LINK1.OBJ`. Its target is
`pixel`. The selected object is the shadow, even though opening the shadow runs Pixel.
To create a document from the Listener on the default image, evaluate

```lisp
(write-text-file "/HOME/USER/DESKTOP/Notes.txt" "Written in the Listener")
```

Press F10 and enter `desktop`. Click Notes.txt to edit it in EMACS. The ordinary Listener icon
starts Lisp without a selection. Each Listener has its own Lisp world.

The make target runs a volatile disk. To keep work between sessions, copy the built disk once to
a new personal image and launch that image without `--disk-volatile`. For example, from the repo root

```sh
make build/cons32-desktop build/kernel.c32n build/desktop-v2.img
mkdir -p "$HOME/.cons32"
cp -n build/desktop-v2.img "$HOME/.cons32/objects.img"
build/cons32-desktop --graphics v2 --disk "$HOME/.cons32/objects.img" build/kernel.c32n
```

## Object model in the first implementation

An **object** has an ID, a class and a default action. Its **presentation** is the icon and
label the user sees. Its **view** is a window created by an action. A window slot can be reused
and is never persisted as an ID. A **shadow** is an object with a reference to another object.
Inspect follows the presentation to its own entry. Open follows references to the terminal object.

The separation of identity from titles draws on the [Workplace Shell object ID](https://www.os2.kr/komh/os2books/os2tk45/wpsguide/230_L3_WorkPlaceShellSetupS.html).
The shared target follows the [OS/2 shadow model](https://en.wikipedia.org/wiki/Shadow_%28OS/2%29).
A typed value that a command can consume directly is inspired by [CLIM presentations](https://www.lispworks.com/documentation/lw43/CLIM/html/climguide-23.htm).

| Operation | Result today |
| --- | --- |
| Change NAME or rename a descriptor within DESKTOP while keeping its ID | Existing shadows resolve. Each shadow retains its own name and icon. |
| Change the original TARGET and refresh | All shadows open the new target. |
| Delete the shadow file | The original and other shadows remain. |
| Delete the original or move it outside the folder | References display an error after refresh. Restoring the ID reconnects them. |
| Copy a descriptor unchanged | Duplicate IDs disable both entries and their references. Assign a fresh ID for a separate object. |
| Rename an ordinary file | Its synthetic name-based ID changes. Use a document descriptor with a stable ID when this matters. |
| Open a folder | LS lists its entries. The current desktop stays rooted at the user's DESKTOP directory. |

The desktop reads the configured USER on boot. This is a namespace convention on a shared
guest disk. It provides no access control. Directory order determines icon positions. The first
scan creates defaults only if the directory itself was missing. An interrupted seed can leave a
partial folder. A later scan respects the contents rather than reconstructing missing defaults.

### Data flow and cost

```text
 /HOME/<user>/DESKTOP                     GUI task
   .OBJ / file / folder  -->  read + validate IDs  -->  cached objects
                                                           |
 pointer / F10  -->  hit test or ID lookup  -->  inspect / open / make shadow
                                                   |         |          |
                                            glyph card   new task    new .OBJ
                                                   |         |       + rescan
                                                Listener     |
                                                  console / LIBGUI window
                                                           |
                                      V2 compositor (CORE, DRAW, glyph plane)
```

The GUI resolves edges after reading all entries, so a shadow can precede its target. It looks
up each direct edge once per scan and bounds each walk by the entry count. The static table
takes roughly 10 KiB for 32 entries. A page draws at most eight icons. The desktop rescans on
entry, the desktop command and shadow creation. External edits become visible at refresh.
The modal inspector covers the underlying glyph cells and replays exposed consoles when closed.
The inspector queues a fixed Lisp form with escaped strings into a fresh console. No object file
is loaded as Lisp source. A valid program descriptor can run guest code when explicitly opened.

The compositor owns input and window stacking. The kernel still supplies general tasks, files,
consoles, ports and shared memory. The [LIBGUI protocol](../../../spec/abi/libgui-v1.md) and
[graphics driver](../../../spec/abi/libg2-driver-v1.md) have no desktop object semantics.

## Proposed extensions

### Multiple views and durable identities

A project folder should show a sprite, a song, a source buffer and a runnable game. A shadow
of the sprite on the desktop should open the same image as the project entry. Dragging either
into CREATE should bind that asset. Dragging a sprite template out of a templates folder should
create independent pixels and a fresh ID.

Introduce a per-user catalogue before supporting moves between folders. Index durable IDs to
backing entries across registered roots, with a rebuild command and a visible conflicts view.
Keep label, icon override, position and view mode in the containing presentation. Treat a move
as a change of parent, a copy as a new ID and a shadow as a new reference. Use non-recycled
IDs for generated objects so creating another file at an old path cannot revive a deleted object.
FAT change stamps detect revisions. They change on edits and cannot identify an object.

For drag and drop, resolve both source and destination, ask the destination which operations
it accepts, and show the selected verb before release. Recheck both revisions at drop time.
Reject an unexpected replacement or missing destination. Initially support only same-volume
moves, explicit copies and shadows. A failed copy must leave the source intact.

### One action service in user space

Define a versioned desktop port separate from the window protocol. Start with lookup, describe,
list actions, invoke and subscribe to changes. A request carries a reply port, request ID, version,
object reference and verb. Use bounded shared ranges for larger property lists or previews.
The receiver validates offsets and lengths and releases every mapping on completion or failure.
Resolve references again on invocation. Report ambiguity, stale generation, missing target,
unsupported verb and handler exit distinctly.

Built-in actions can stay in the GUI. Run application handlers and extensible Lisp methods in
other tasks. Never wait synchronously for a handler while draining compositor input. A handler
registers a class, verbs, accepted argument types and an endpoint. Expire registrations when
the task exits. Keep a generic inspector and file opener available if an optional handler fails.

### A Listener that participates in the desktop

The current tuple is a snapshot. The next step is a Lisp client with a structured reference,
an inspector and typed results. A proposed session would look like this.

```lisp
(defparameter *hero* (desktop-find "hero"))
(desktop-inspect *hero*)
(desktop-invoke *hero* :open)
```

Represent persistent references by catalogue identity and ID. Runtime values such as a live Lisp
list use a session generation, owner endpoint and opaque token. The owner keeps the value reachable
while a presentation holds it. Release it when the last view closes. Expired values display as
unavailable after a restart. No Lisp pointer crosses the port or enters a descriptor.

Use the guest's [exact-type dispatch](../../../spec/lang/lisp-v1.md) for class-specific actions.
A presentation records a reference, type and bounds alongside visible text. Clicking a printed
sprite can then supply the sprite argument of a command. Repainting, scrolling and replacing
text must update those bounds together. The [McCLIM manual](https://mcclim.common-lisp.dev/static/manual/mcclim.html)
provides background on presentations and command interaction.

### Clipboard, rendering and acceptance tests

Use the existing typed clipboard to offer independent representations of one selection. A sprite
can offer a reference, sprite bytes and a text path. Paste as link requires a resolvable reference.
Paste as copy should work from bytes after the producer exits. A live embedded view needs explicit
ownership, update and failure rules before it can be supported.

Keep visual effects optional. A PP program can render a selection halo or drag preview into a
bounded surface through CORE. Reserve a plain outline fallback and measure frame edges, CPU work,
VRAM use and input latency under overlapping windows before enabling effects by default.

Run `make test-gui-v2-objects` for the current disk, inspector and Listener tests and
`make test-gui-v2-desktop` for stacking, clipping and input. Gate the extensions on cross-folder
moves, stale references after restart, a handler dying during a drop, pasted snapshots after
producer exit, and clickable Lisp results surviving scroll and occlusion.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
