<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0077. Share a protected program between its threads

Status: proposed. Extends [0073](0073-user-mode-default-and-restartable-instructions.md).

## Context

The protected test kernel in ABI v18 serves a single thread. Music starts a second
entry in the same program to run its editor. Graphics, sound and clipboard clients
also use `TaskSpawnFn`. Their function pointers refer to the existing executable.
Their mutable objects and allocator must stay shared.

## Decision

Keep the existing export. Each program has a leader that owns image and heap frames.
A sibling starts at a virtual address in that image's text. Its private page directory
refers to the shared leaves and has a private first leaf for its stacks, default pair
arena and parameter page. The kernel publishes new image and heap mappings under the
scheduler lock, and invalidates translations after changes. It keeps each task's borrowed
device mappings separate. Cross-thread communication uses globals or heap pointers.

When a leader ends, end every sibling. A thread inside a file operation finishes with
its own kernel buffer and exits in the file-system unlock path. Killing a thread releases
its claim on the program lock. The scheduler remains preemptive across user critical
sections. No new MMU control, instruction or context field is required.

## Extension to ADR 0076

Keep DI and EI inert in user mode. In addition to the stack and IE selectors, emulate
RDCTX 8 through 10 from this thread's own pair tuple. A short RDCTX 18 at the saved
continuation of a successful device word operation returns zero once. It never exposes a
kernel bus response. All other privileged reads remain unavailable.

[Kernel ABI v19](../../spec/abi/kernel-v19.md) specifies the additional checked graphics
and sound requests. They amortize MMU exits over related operations. The device owner
still holds the commit and upload rights. Clients without the claim draw into their own
RAM surfaces and notify the display owner of damage.

## Consequences

Each thread consumes its own kernel task slot and stack pages. It shares the program's
64 reservation records. Initializing a thread takes a directory and first leaf copy of
the relevant ranges. Private stacks at identical virtual addresses let the C runtime
cache stack bounds. Passing an address of a local to a sibling is invalid.

See [kernel ABI v19](../../spec/abi/kernel-v19.md).
