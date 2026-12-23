<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# ÆVUM kernel ABI v10 · Task message ports and shared memory

This extension to [kernel v9](kernel-v9.md) is identical on both graphics
devices. It appends nine shims to the profile build, preserving every earlier
address, the task record and the kernel info block. The public declarations
are in [kernel.h](../../kernel/include/kernel.h).

## Exports

Count from zero, including the nine entries in `kernel/profile_exports.h`.
The profile build has 113 exports through GraphicsRestores before this
extension. These indices describe the existing shim layout.

| Index | Call | Result on success |
| ---: | --- | --- |
| 113 | `PortCreate(name)` | A positive handle owned by the calling task |
| 114 | `PortFind(name)` | The current positive handle for a named port |
| 115 | `PortClose(port)` | 0 after discarding the queue and cancelling unanswered calls |
| 116 | `MsgSend(port, request, reply)` | 0 after posting or receiving the requested reply |
| 117 | `MsgReceive(port, out, wait)` | 0 after consuming the oldest message |
| 118 | `MsgReply(token, reply)` | 0 after delivering one reply to the waiting caller |
| 119 | `ShmCreate(bytes)` | A positive handle to a zero-filled buffer held by the caller |
| 120 | `ShmMap(handle, offset, bytes)` | A pointer to the byte range, retaining the buffer for this task |
| 121 | `ShmClose(handle)` | 0 after dropping this task’s reference |

## Ports

One task owns each port. Any task with its handle may send. Only its owner
can receive, reply or close. A task may own multiple ports. Handles are
opaque, valid within one boot and never reused in that boot. Closing and
recreating a service under the same name yields a different handle.

The system has 20 ports (`PORT_CAPACITY`). It had 16 until the object server
([objects-v1](objects-v1.md)) took one for every session, which would have left the
desktop one fewer. The number may grow, so a program must not count on it. Each holds eight complete
messages (`PORT_DEPTH`). A non-null name is a case-sensitive, nonempty
string of up to 15 bytes plus its terminating zero (`PORT_NAME_SIZE` is 16).
Names are global. The kernel takes a copy. Pass NULL to PortCreate for an
anonymous port, then convey its handle to a peer in an application message.
Lookup never waits or pins the result. A service can disappear between
lookup and send.

## Message layout

Each `KMessage` is 64 bytes in the native ABI. Supply a word-aligned record
entirely inside RAM. The first four fields are unsigned 32-bit words.

| Offset | Field | Meaning |
| ---: | --- | --- |
| 0 | sender | Kernel-supplied task ID of the writer at send or reply time |
| 4 | token | Kernel-supplied single-use reply token, zero for posts and replies |
| 8 | type | Application-defined value |
| 12 | size | Number of significant payload bytes, 0 to 48 inclusive |
| 16 | data | 48 bytes (`MSG_BYTES`), with the unused tail zeroed by the kernel |

The kernel ignores the writer's sender and token fields. It interprets no
type or payload. It copies bytes, never follows a pointer inside them and
grants no ownership or lifetime to referenced memory. Programs on this
machine cooperate in a single address space. Anonymous handles and tokens
provide routing and lifetime checks, not isolation. Task IDs can be reused.
Use a port handle for a durable return address within a session.

## Sending and receiving

- A null reply pointer makes MsgSend a one-way post. It returns once the
  message is queued. The post survives sender exit. Successful enqueue
  does not guarantee that a receiver will consume it.
- A non-null reply pointer requests a synchronous call. After enqueue the
  caller sleeps until the owner replies or the port closes. The request
  and reply may use the same record. The kernel keeps the reply separately
  until the calling task resumes and copies it out. A full request queue
  cannot prevent a reply.
- MsgReceive with `MSG_POLL` (0) returns immediately. With `MSG_WAIT` (1)
  it sleeps while the queue is empty. One receive frees one slot, even
  if a reply is still pending. The owner can receive several calls before
  replying and can reply out of order.
- Only the owner that received the request can redeem its token. A failed
  reply validation leaves a live token available for retry. A successful
  reply completes the call even if the server immediately closes its port.
- A full queue always returns busy before enqueue. The kernel never drops
  an older message to make room. An application can retry, coalesce updates
  or apply backpressure at its own boundary.

The receive check, installation of a wait and enqueue are serialised by the
scheduler lock. A woken reader rechecks its queue because the requesting
task may have ended before the reader ran. Waking a held task preserves the
hold. The kernel checks cycles consisting solely of synchronous MsgSend
calls, including a call to one's own port. It cannot detect cycles involving
other waits. There is no timeout. Use one-way messages and a return port
when the caller must continue servicing work.

## Task exit and errors

Exit, kill and fault cleanup act before the task slot is released. Closing a
port, explicitly or by owner exit, discards queued posts and wakes all its
unanswered callers with `KERR_NOT_FOUND`. A client ending before receipt
removes its queued request. Ending after receipt invalidates its token.
Neither cancellation can roll back work a server already performed.

| Result | Condition |
| --- | --- |
| `KERR_NOT_FOUND` | No such name, stale send destination, or server closed before reply |
| `KERR_EXISTS` | Name already registered |
| `KERR_NO_SPACE` | Port table full or a fresh handle or token cannot be issued without reuse |
| `KERR_INVALID` | Bad name, buffer, payload size, wait option, owner operation or reply token |
| `KERR_BUSY` | Queue full, empty poll, synchronous cycle, or a required sleep is illegal here |

## Shared memory

Use a shared buffer for a command stream or other large payload. The kernel
allocates a contiguous run of 4 KiB pages from the main RAM pool. It clears
the requested bytes before publishing the handle. The base is page aligned.
The limit is 32 live buffers system-wide (`SHM_CAPACITY`), each 1 byte to
2 MiB (`SHM_MAX_BYTES`), subject to the free contiguous space in the pool.
There is no fixed reservation for buffer contents.

- ShmCreate returns `KERR_INVALID` for a size outside those limits,
  `KERR_BUSY` inside ProgramLock, or `KERR_NO_SPACE` if no slot, fresh
  handle or run is available. Handles are never reused during a boot.
  The creator holds the buffer even before its first map.
- ShmMap accepts a live handle from any task. The offset is zero-based.
  The requested range must be nonempty and entirely inside the original
  byte count, excluding page padding. On failure it returns NULL without
  acquiring a reference. On success the result is the common base plus the
  offset. The caller must check alignment before using a typed pointer.
- Each task holds at most one reference per buffer. Mapping other ranges
  or mapping again keeps that one reference. Every task using the buffer,
  including a thread of the same program, should obtain its own mapping.
  A close releases all the caller's mappings for that buffer. Coordinate
  uses across libraries in the same task. A stale handle or a close by a
  task without a reference returns `KERR_INVALID`.
- Exit, kill and fault release the task's references, including an allocation
  still being cleared. The final release returns the pages to the pool.
  Other tasks' references survive the creator's exit. Stop using a pointer
  before releasing it. Never pass the run to PagesGive or free.
- This is cooperative sharing. The handle and bounds checks guard lifetime
  and range mistakes. There is no memory protection, write exclusion or
  device completion tracking. Shared RAM is separate from VRAM.

### Handing off a command buffer

`KSharedRange` is a suggested 12-byte payload with three consecutive native
words, a signed `handle`, unsigned byte `offset` and unsigned byte `size`.
Use memcpy to pack it into `KMessage.data` and set `KMessage.size` to
`sizeof(KSharedRange)`. The message calls treat these as ordinary bytes.

1. The producer creates and maps a buffer once. It writes commands directly
   into one range and sends its descriptor with a synchronous MsgSend.
2. The consumer checks the message type and length, unpacks the descriptor
   and calls ShmMap. It validates its own command format and reads the
   bytes in place. It replies with an error if it cannot use the range.
3. A success reply after the final read lets the producer reuse the range.
   If a device reads the range asynchronously, wait for its completion
   before signalling reuse. Closing a port alone gives no such guarantee.
4. For pipelining, keep both mappings open and alternate ranges. Post a
   descriptor for each ready range and return an acknowledgement identifying
   the finished range through a return port. A full queue leaves ownership
   with the producer. Each task closes once when finished with the buffer.

A queued descriptor by itself keeps no pages alive. Retain a reference
until the receiver confirms that it mapped the buffer. If the last holder
exits first, even an already queued descriptor fails to map. An acknowledgement
of a mapping alone gives no permission to overwrite data still being read.

## Verification

`make test-kernel test-kernel-v2` exercises [queue ordering, ownership,
cancellation and task cleanup](../../kernel/test/ipc_test.c) and [shared
memory bounds, reuse, interrupted allocation and lifetime across task
exit](../../kernel/test/shared_memory_test.c).
`make bench-ipc` runs on V1 and V2. Each run starts two separately loaded
instances of a [guest program](../../tests/benchmarks/ipc/main.c). The server
announces an anonymous port through a named port, then echoes empty and
full messages.
The client times 128 round trips per size including dispatch, validation
and both task switches. For 4 KiB and 64 KiB ranges the client alternates
two offsets and writes the first and last word. The server maps on every
call and returns their sum, either directly or after one extra full memcpy
to a private buffer. Both paths send the same descriptor. This measures
handoff and copying. Loading, discovery, allocation, command generation,
rendering, logging and shutdown are outside the measurement.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
