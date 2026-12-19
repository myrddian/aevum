<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v17 · Stack faults repaired (ADR 0073)

[Kernel v16](kernel-v16.md) ends a protected task at its first fault. With the restartable
instructions of [ADR 0073](../../docs/adr/0073-user-mode-default-and-restartable-instructions.md),
every user instruction can be retried at PC once its page is mapped, so v17 repairs one kind of
fault: the first touch of a stack page. It adds no export, no error and no frame word, and
changes nothing outside protected programs. Everything in v16 not named here stands.

## Stacks

At start only the top page of each stack is mapped: `00383000` for the data stack and `003C3000`
for the return stack, which holds the `TaskExit` return. The ranges and guard holes of the
[v16 layout](kernel-v16.md#programs) are unchanged.

A load or store to an absent page inside either range, MMU status `82` or `8A`, is repaired: the
kernel takes a page for the task, clears it, maps it read and write, and resumes the frame at PC.
The instruction runs again from its start, or from the progress it committed (ADR 0073 rule 3).
A page once mapped stays until the task ends, which frees it with the task's other pages. The
repair runs as the task, on its own stack slot with interrupts enabled, like any other exit that
is not a fast system call.

Every other fault still ends the task with -1 and a `TRAP task` line: an instruction fetch, a
denied access, an absent page outside the stacks, a stack overflow or underflow past the range,
which the stack bounds check reports, and a repair that finds no free page.

## Pointers

A system call's pointer into an untouched stack page maps that page as the access would, before
the range is checked, so a program may pass a local variable it has not yet written. Pages are
only added while a process lives and a process has one thread, so a checked page still cannot be
unmapped while a service runs. Pointers anywhere else are checked exactly as in v16.

## Tests

The [protected test program](../../tests/kernel/protected/ptest.c) adds a check before its copy
checks: 8 KiB of locals spanning the lower pages of the return stack, which a system call writes
into first and then `FILLW` and `MOVEW` cross, each faulting part way. The words must all hold the
fill, and the [test kernel](../../tests/kernel/protected/main.c) requires at least two repairs.
The same `make test-mmu-kernel-model` and `sh fpga/test/compact/test.sh --mmu` runs cover it.

## Not in this release

Demand paging of the image, the heap and memory-mapped files; growing a stack past its range;
reclaiming stack pages before the task ends; and the remaining items of v16.
