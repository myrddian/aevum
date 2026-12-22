<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0044. Task message ports

13 December 2026. First implementation. The owner directed that GUI operations
belong to the GUI program and that the kernel provide message passing. The
capacity and blocking choices below are initial implementation decisions.

## Context

The [GUI session](0028-gui-session-support.md) runs as a task. Programs need
a way to contact an already running service without redirecting input and
output. [Text pipelines](../../spec/abi/kernel-v5.md) attach at launch.
Virtual consoles carry input and display content. Neither has a reply
contract for independent callers.

## Decision

Add [task message ports](../../spec/abi/kernel-v10.md). Give the kernel
responsibility for discovery, bounded queues, sender identity, reply routing,
sleep and cleanup. Leave protocol versions, operation codes, resource handles
and policy to the communicating programs. A service runs on its own stack.
A caller never enters a service through a function pointer.

Use copied records for small control messages. A single-reader FIFO has
one potential sleeping receiver. A task making a synchronous call already
cannot issue a second call, so one reply slot per task suffices. This bounds
storage independently of traffic and lets a server answer a call with a
full inbox. Reject overflow immediately so a producer can keep serving its
own queue. Retain one-way posts for notifications and asynchronous protocols.

Use shared main RAM for bulk data. Programs already share an address space,
so mapping amounts to checking a range and keeping the pages alive. A normal
program heap can disappear at exit. Give each buffer a pool run independent
of the creator and a reference per participating task. Attach on a successful
map so a sender cannot force a receiver to retain unwanted buffers. Keep the
small message queue independent of allocation and release. A queued descriptor
can go stale, so a sender must retain the buffer through the initial handshake.

## Consequences

The initial port and call tables occupy about 14 KiB in kernel RAM. They
require no per-send allocation. Interrupts can run during longer table walks.
Task cleanup cancels pending work and prevents delayed replies from reaching
a reused task slot.

An unresponsive live server can stall a synchronous caller. Applications
with interactive loops should post and poll, batch requests, or use a worker.
Sharing adds 772 bytes of kernel tables and counters, plus the pages in
use. Applications agree on when each range is safe to reuse. Waiting on
several sources and timed calls remain separate design questions.

A GUI client library can use this transport alongside existing consoles.
Window management, drawing and composition stay in the GUI program.

## Handoff measurement

On 13 December 2026, `make bench-ipc` measured mean guest clock edges
over 128 synchronous round trips per case. Two independently loaded programs
exchanged a 12-byte range descriptor and a reply. The receiver checked the
range each time. The copy column includes one additional full memcpy into
private RAM before the receiver samples the first and last word.

| Range | V1 in place | V1 with copy | V2 in place | V2 with copy |
| --- | ---: | ---: | ---: | ---: |
| 4 KiB | 8,133 | 18,238 | 8,146 | 18,248 |
| 64 KiB | 8,149 | 163,563 | 8,160 | 163,575 |

At the reference 16 MHz, the V2 handoff for 64 KiB takes 0.51 ms in place
and 10.22 ms with the copy. Batch commands into a range to pay for a single
handoff. The [benchmark](../../tests/benchmarks/ipc/main.c) excludes buffer
creation, generating and executing the commands, and any upload to a device.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
