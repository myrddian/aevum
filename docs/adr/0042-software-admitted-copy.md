<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0042 · Software admission for single-list FPGA COPY

Accepted for the single-list MiSTer implementation.

The kernel owns the private list and descriptor copies submitted to the sequencer.
It can validate a COPY's static addresses, direction and length once before START.
The transfer then needs a word counter, the two addresses and one word of read data.
[ADR 0032](0032-sequencer.md) defines the scheduling contract.

The descriptor keeps its v12 four-word layout. Both addresses are byte addresses
aligned to four bytes. A count of one transfers four bytes. Software checks the
complete extent of each side, verifies the job's authority and rejects invalid
descriptors before starting the list. Byte-oriented operations with odd lengths or
unaligned addresses run on the CPU. The byte-copy APIs preserve neighbouring bytes.

The FPGA reads the admitted descriptor in its usual four bus grants and issues
a source read and a destination write for each word. Only a completed write
increments progress. The target still decides live access, busy and fault responses.
Valid COPY bus edges, cancellation and terminal timing follow the C reference.
Direct MMIO submission on this FPGA profile requires the same software admission.
The C reference and the legacy four-channel image retain their raw descriptor diagnostics.
STREAM retains its ring validation.
