<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v18 · Sparse protected processes

This extends [v17](kernel-v17.md) for a single user thread in a 32-bit virtual address
space. Page size remains 4096 bytes. No export numbers, trap frame fields or device addresses
change. Physical RAM capacity limits resident memory, independently of virtual addresses.

## Address map

| Virtual interval, end excluded | Use |
| --- | --- |
| `00000000–00002000` | Unmapped guard |
| `00002000–00004000` | Shared read-only executable slots and stubs |
| `00010000–00300000` | Small image, starting at the low end |
| `00300000–00400000` | Parameters, pair heap and two bounded stacks as in v16 and v17 |
| `00800000–00C00000` | Revocable sequencer DATA views |
| `01000000–40000000` | An image too large for the small image window relocates here instead |
| `40000000–F0000000` | Private heap reservations, highest available address first |

Other pages stay absent. This includes device addresses, handled by drivers. The system
driver also permits reading RAM_SIZE at `F005D000` for the C library's block operations.
It reports physical capacity. It is never a bound on user pointers.

## Image faults

The loader rounds the end of text to a page and resolves the ELF against the chosen virtual
base. It retains a private relocated copy of initialized bytes in RAM until exit. It reserves
no backing for full BSS pages. On the first permitted access, including instruction fetch,
the kernel installs a private frame from that copy or a zero page. Text is executable and
read-only. Data and BSS are writable and never executable. A denied access, a hole or a fault
that cannot obtain a frame ends the task. Checked kernel copies can also materialize a page.
An invalid copy returns -14 and cannot write text.

## Heap and libc

`TaskMem(TaskId(), out)` reports virtual stack bounds, the image and the first 16-page
arena. Other tasks' layouts are private. `PagesTake(n)` reserves a contiguous virtual run.
Zero, overflow, exhaustion of the address range or all 64 run records including the first
arena return zero. Successful reservation does not promise physical memory. Reads and writes
allocate zeroed frames on first touch. Leaf tables are allocated as required.

`PagesGive(base)` accepts only the exact base of a later live run. It releases resident
pages and empty additional leaf tables, invalidating translations before resumption.
All other bases are ignored. Exit, kill and unrepaired faults release every private page.
A reused virtual address has no access to its previous contents.

Link programs with `cons32-ld --libc build/libc.o`. The usual entry initializes the buddy
allocator. `ProgramLock` and `ProgramUnlock` balance up to 16 levels within the process
without masking interrupts. Underflow or overflow ends the caller with -4. No other thread
can use this heap. `PagesTakeCode` stays privileged.

## Verification

The [libc guest](../../tests/kernel/protected/heap.c) relocates a sparse image spanning
two leaves, uses calloc and free, reserves 64 MiB, touches three distant pages, checks
pool usage, releases the reservation and checks fresh zeros on reuse. Its parent checks
that exit restores the pool count. Run `make test-mmu-kernel-model` and
`sh fpga/test/compact/test.sh --mmu` at both RAM sizes.
