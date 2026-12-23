<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Objects v1

The object server, `/BIN/OBJSERV`, holds the class registry and answers questions about it on the
[port](kernel-v10.md) `objects.v1`, with or without a desktop. Programs ask through LIBOBJ
(`/SYS/LIB/LIBOBJ.O`, [aevum_object.h](../../compiler/runtime/include/aevum_object.h)). The kernel starts
the server beside the session from the line `SERVICE=/BIN/OBJSERV` in `/SYS/BOOT.CFG` and restarts it when
it ends ([the service](kernel-v1.md#session)). An image without that line has no object server.

The registry describes object classes, one text file a class, `/SYS/CLASSES/NAME.CLS`, and nothing else.
The system image ships a file for each of LIBKIT's and the desktop's classes.

## Class files

A file is at most 512 bytes and holds no NUL byte. It holds one `KEY=value` a
line, in any order. Lines are split at LF and lose a CR and spaces at their
end. A blank line, or one that starts with `#`, is skipped. No value is empty.

| Key | Value |
| --- | --- |
| `CLASS` | Required. 1 to 15 printable ASCII bytes without spaces, commas or `/`. Case sensitive |
| `VERSION` | Required. A decimal number from 1 to 65535 |
| `SERVER` | Required. Where the code runs: `app`, `process`, `program` or `desktop` |
| `NAME`, `ICON` | Up to 31 and 15 bytes: what a person sees, and a theme icon name. Required unless `SERVER=app` |
| `CODE` | Up to 95 bytes: the absolute path of the module or program. Absent for `SERVER=desktop`, required otherwise. For `app` it lies under `/SYS/` with no `..` component |
| `RUN` | For `SERVER=program` only: `window`, the default, or `console` |
| `INTERFACES` | Up to 63 bytes: names of 1 to 15 bytes from `a` to `z` and `0` to `9`, with commas between |
| `FILES` | Up to 31 bytes: suffixes, each a dot and 1 to 7 letters or digits, with commas between. Kept in upper case |

An unknown key, a repeated key, a bad value or a missing required key makes the
whole file invalid. The server does not check that `CODE` exists.

## Scanning

The server reads the folder into memory when it starts, before it creates its port, and again on each
rescan. No other request reads the disk. A scan takes the files whose names end in `.CLS` in either case,
sorts them by name without regard to case and reads the first 64 of them, valid or not. Folders and other
files are skipped. A list of the folder that does not fit the server's 16 KiB buffer counts as over 64, and
no file of it is read.

- A file that gives no class logs `OBJSERV class error NAME.CLS:LINE` on console 1. LINE is the first bad
  line, 0 for a file that could not be read or is over 512 bytes, and -1 for a fault of the file as a
  whole, a NUL byte among them.
- When two files claim one `CLASS`, both are left out, and so is every further one. Each logs
  `OBJSERV class error NAME.CLS: duplicate`.
- When two classes claim one suffix, the first in file name order gets it. The later one loses only that
  suffix and logs the same `duplicate` line.
- A problem of the folder logs one more line, `OBJSERV class error: ` and one of `Over 64 classes`,
  `No classes in /SYS/CLASSES` or `/SYS/CLASSES CODE` when the folder cannot be listed, with the kernel's
  error code. A missing folder counts as an empty one.

The scan's **problem** is one line for its first fault, or empty: `Bad class file NAME.CLS`,
`Suffix taken: NAME.CLS`, `Over 64 classes`, `No classes in /SYS/CLASSES` or `Cannot read /SYS/CLASSES`. A
folder that is missing, empty or not read leaves no classes, and the server runs all the same. A scan
without a fault prints nothing.

A **rescan** reads the disk beside the list in use, and every request is answered from that list until the
new one is complete.

## LIBOBJ

| Call | Result |
| --- | --- |
| `obj_class_list(out, capacity)` | The number of classes, in name order of their files, copied to `out`. `KERR_NO_SPACE` when `capacity` is less or the caller has no room to map the list, with nothing copied. A null `out` asks for the number alone |
| `obj_class_find(name, out)` | 0 and the record, or `KERR_NOT_FOUND`. A name of over 15 bytes is not found without asking the server |
| `obj_class_rescan()` | The number of classes, from a scan that began after the call, or `KERR_IO` when that scan ended early |

Each can also return an error of `ShmCreate` or one of these:

- `OBJ_NO_SERVER` (-100): no object server answered. It is not `KERR_NOT_FOUND`, which means that the
  server knows no such class.
- `KERR_BUSY`: the server took no more requests.
- `KERR_NO_SPACE`: the caller has no room to map the record or list that it asked for.

**Retry.** A missing port, a port that closes before the answer, a full port and a `KERR_BUSY` answer are
tried again every 20 ms for 2 seconds. This covers a restart of the server, so a program that is waiting
when it ends gets its answer from the next one. After one `OBJ_NO_SERVER` the program's later calls look
once, without waiting, until one finds the server. A server that takes the request is waited for without
limit.

## Records

`ObjClassInfo` is 268 bytes: the 16-byte name, the 32-bit version, server and run, then the 32-byte label,
16-byte icon, 96-byte code path, 64-byte interfaces and 32-byte suffixes. Every string ends in a NUL, and
an absent key leaves it empty. `server` is 1 `app`, 2 `process`, 3 `program` or 4 `desktop`. `run` is 1
`window` or 2 `console` for a program and 0 otherwise.

`ObjClassTable` is 17,224 bytes: the 32-bit generation and count, the 64-byte problem, then 64 records in
file name order, zeroes after the last. The generation is 1 after the server's first scan and one more
after each rescan. A restarted server starts at 1 again.

## Protocol

The client and server share [protocol.h](../../system/libobj/protocol.h). A client sends its request with a
reply token, and the reply carries one signed status in `type` and no data. Records travel in a
`KSharedRange` that the client makes. The server releases its mapping before it answers.

| Type | Payload | Reply |
| --- | --- | --- |
| 1, class list | `KSharedRange` of exactly 64 records | The number of classes. The records after them are zero |
| 2, class find | `ObjClassFind`: a `KSharedRange` of exactly one record, then a 16-byte zero-terminated name | 0, or `KERR_NOT_FOUND` with the range left as it was |
| 3, class rescan | Empty | The number of classes |
| 4, class watch | `ObjClassWatch`: a `KSharedRange` of exactly one `ObjClassTable`, then the watcher's port | None: a post only |

A wrong size, a name without a NUL, a range that cannot be mapped, a watch sent with a token and any other
type are answered `KERR_INVALID`.

**Rescan.** A caller is answered from a scan that began after its request was taken. One that asks during a
scan waits for the next, which all who asked by then share. At most 8 callers wait for that next scan, and
one more is answered `KERR_BUSY`. If the scan cannot start, its callers get the kernel's error. If its thread is
killed or traps, they get `KERR_IO` within about 10 ms, and those who wait for the next scan get that one. Either
way the old list stays in use, its generation is the same and watchers are told nothing. A rescan can also be posted. It is then not answered, and is dropped if the scan cannot start.

**Watch.** A program that keeps the list posts a watch request. The server fills the range and posts to the
watcher's port, now and until that port closes:

| Event | Payload | Meaning |
| --- | --- | --- |
| 101, table | The range's 32-bit handle | The range holds the list |
| 102, changed | Empty | A rescan is complete. Post a new watch request to read the list |

- A table event is posted before a changed event for a later scan. Several scans may give one changed event.
- A watcher whose port is full gets its events once there is room. It must keep its range until the table
  event. A new request from the same port replaces one whose event is still to come.
- There are 4 places. One is freed when an event finds its port closed. When none is free the server posts a
  changed event to every watcher, which frees the places of those that have gone, so a changed event can
  come without a rescan. If all four are alive, the new request is dropped, as a malformed one is.
- Watches end with the server, which posts nothing about it, and the next server does not know them. A
  watcher looks for the port with `PortFind` from time to time. When it finds a new one, it frees the range
  of a request that is still open, as no event will come for it, and posts a new watch request there.

The desktop is such a program: it [keeps a copy of the list](libgui-v1.md#class-registry) and shows its problem
in the bar.

One server runs at a time. A second one prints `OBJSERV: objects.v1 is taken` and ends.

## Tests

`make test-class-file` checks the class file rules on the host, over the shipped files too.
`make test-objserv` runs the [object server test](../../tests/integration/objserv.py) on the shell image. Its
[probe](../../tests/integration/objserv/class_probe.c) lists, finds and rescans through LIBOBJ and sends
malformed requests, while the test breaks and doubles class files, fills the folder past 64, removes it and
puts a file in its place, asks for rescans together and during one, ends a waiting caller, ends the server
and its scan under one, and boots an image that has no server. `make bench-classes` measures the scan and the lookup,
and what the server costs the desktop's start and the page pool.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
