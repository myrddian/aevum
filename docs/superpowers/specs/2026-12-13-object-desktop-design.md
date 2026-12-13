<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 object desktop

The object desktop lives in the V2 GUI. The [desktop object format](../../../spec/abi/libgui-v1.md#v2-desktop-objects)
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

## Object model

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
| Delete the original or move it outside the DESKTOP tree | References display an error after refresh. Restoring the ID reconnects them. |
| Copy a descriptor unchanged | Duplicate IDs disable both entries and their references. Assign a fresh ID for a separate object. |
| Rename an ordinary file | Its synthetic name-based ID changes. Use a document descriptor with a stable ID when this matters. |
| Open a physical folder | Its children replace the icon column. Up returns to its parent. Folder descriptors still run LS. |
| Drag a valid descriptor onto a visible folder or Up | FileRename moves the entry. References resolve across the tree. |
| Pin a nested object to the desktop | A shadow appears at the root. Make shadow creates a sibling in the same folder. |

The desktop reads the configured USER on boot. This is a namespace convention on a shared
guest disk. It provides no access control. Directory order determines icon positions. The first
scan creates defaults only if the directory itself was missing. An interrupted seed can leave a
partial folder. A later scan respects the contents.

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
up each direct edge once per scan and bounds each walk by the entry count. The GUI reads physical
folders breadth first, keeping siblings contiguous, and builds a case-insensitive ID index.
It reserves 128 entries and 256 hash buckets. One reusable directory buffer bounds stack use.
A page draws at most eight icons. Opening a child or going up selects a cached range. The GUI
rescans on entry, explicit refresh and changes it makes. External edits become visible at refresh.

A drag checks both revisions before moving the descriptor, and the disk refuses name collisions.
A concurrent writer can still change the source between the stamp check and rename. A future
conditional rename primitive would close that gap for any file client. There is no kernel GUI API.

The modal inspector covers the underlying glyph cells and replays exposed consoles when closed.
The inspector queues a fixed Lisp form with escaped strings into a fresh console. No object file
is loaded as Lisp source. A valid program descriptor can run guest code when explicitly opened.

The compositor owns input and window stacking. The kernel still supplies general tasks, files,
consoles, ports and shared memory. The GUI owns a separate
[desktop automation port](../../../spec/abi/libgui-v1.md#desktop-automation-port).
The window protocol and [graphics driver](../../../spec/abi/libg2-driver-v1.md) stay unchanged.

## Live Lisp actions

The [desktop Listener](../../../spec/lang/lisp-v1.md#desktop-listener) starts with
`--desktop` and loads `/LISP/DESKTOP.LSP` into a fresh world. Each lookup returns a typed
snapshot. The GUI resolves the ID again when asked to act on it. No Lisp pointer crosses a port.

On a fresh disk, open the Listener and register the supplied sprite once.

```lisp
(desktop-add-sprite "hero" "/DEMO/HERO.PX")
(defparameter *hero* (desktop-find "hero"))
(desktop-inspect *hero*)
```

Dismiss the inspector with Escape. Press F10 and enter `desktop mkdir Games`.
Return to the Listener and create a shadow in the new folder.

```lisp
(desktop-make-shadow *hero* "Games")
(defmethod desktop-open ((obj sprite)) (desktop-name obj))
```

Click the shadow. The Listener prints "hero". Replace the method in the same Listener and
click the shadow again to open the image in Pixel.

```lisp
(defmethod desktop-open ((obj sprite)) (pixel-edit obj))
```

A class-specific method claims a named port such as `desk.sprite` for one Listener.
The GUI resolves shadows and posts the target's change stamp without waiting for Lisp.
At an empty prompt, the Listener retrieves the matching snapshot through `desktop.v1`
and dispatches the method. The GUI handles one request per frame. The Listener can
call `desktop-default-open` to use the built-in action without reentering the method.
Quitting releases the class ports and restores the built-in actions.

## Proposed extensions

### Multiple views and durable identities

A project folder should show a sprite, a song, a source buffer and a runnable game. A shadow
of the sprite on the desktop should open the same image as the project entry. Dragging either
into CREATE should bind that asset. Dragging a sprite template out of a templates folder should
create independent pixels and a fresh ID.

Extend the per-user desktop index to registered roots outside DESKTOP. Provide a rebuild
command and a visible conflicts view.
Keep label, icon override, position and view mode in the containing presentation. Treat a move
as a change of parent, a copy as a new ID and a shadow as a new reference. Use non-recycled
IDs for generated objects so creating another file at an old path cannot revive a deleted object.
FAT change stamps detect revisions. They change on edits and cannot identify an object.

For drag and drop, resolve both source and destination, ask the destination which operations
it accepts, and show the selected verb before release. Recheck both revisions at drop time.
Reject an unexpected replacement or missing destination. Initially support only same-volume
moves, explicit copies and shadows. A failed copy must leave the source intact.

### Richer actions and interactive presentations

Extend the desktop port with action discovery, change subscriptions and handlers for
other verbs such as drop. A handler should declare the accepted argument types. Keep
a generic inspector and file opener available if an optional handler fails.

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

Run `make test-gui-v2-objects` for the disk and inspector tests,
`make test-gui-v2-automation` for live method changes, queued clicks and cleanup, and
`make test-gui-v2-desktop` for stacking, clipping and input. Gate the extensions on cross-folder
moves, stale references after restart, a handler dying during a drop, pasted snapshots after
producer exit, and clickable Lisp results surviving scroll and occlusion.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
