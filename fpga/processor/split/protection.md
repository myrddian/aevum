<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CPU execution and protection boundary

The [integrated MMU RTL](mmu.md) implements translation, permission checks
and trap entry in the split CPU. The [software plan](../../../archive/research/compact-mmu-software.md)
covers the remaining kernel work. The default software still runs privileged
and flat. The CSC, physical cache and DMA retain their physical addresses.

```text
   virtual PC + privilege             virtual data address + kind
             |                                     |
   instruction translation              data translation
             +------ sparse 32-bit VA map --------+
             |                                     |
    permitted physical fetch               oldest permitted access
             +----------- CPU request register ----+
                                  |
                           physical CSC port
                                  |
                         RAM / ROM / MMIO

   instruction words + poison -> decode and predict -> execution paths
       -> ordered completion -> architectural write or precise trap
```

## Ownership and issue

The CPU owns privilege, the current map, virtual address, original byte
offset, access type and fault record. A request includes its instruction
PC, next PC and old privilege until completion. Keep them private to the
CPU. Never add MMU, arithmetic or predictor signals to the CSC or devices.
For user mode, split A[31:0] into directory [31:22], leaf [21:12] and
offset [11:0]. The 20-bit virtual page number covers 4 GiB. Keep all
32 physical address bits on the CPU bus. A 32-bit entry preserves all 20 physical
frame bits in [31:12]. Validate the complete frame number against the
installed main RAM before issue. A root change never changes this limit.
Only the privileged identity path can issue physical MMIO or ROM addresses.

* Boot privileged with identity translation. Keep virtual page zero
  invalid in user mode. Require valid and user, W for stores and X for
  fetches. Reject W+X. An unmapped high address faults even when a low
  page with the same offset is valid. A mapped high address can select
  ordinary RAM even at the numeric address of a physical device.
* Keep the [sparse tables](../../../archive/research/compact-mmu-software.md)
  in protected RAM. The first implementation uses two 16-entry TLBs.
  Both 2 KiB caches index within the page offset, so translation can
  overlap bank access. Require physical tag and permission checks before
  consuming any hit, writing a cache word or issuing a request. Preserve
  physical tags for dirty write-back and DMA snooping. Keep a translated
  request registered and off the ALU path. Give explicit data priority
  over speculative fetch for shared resources. Measure hit latency and
  refill cost separately before selecting the TLB sizes and refill path.
* F may request only executable RAM or privileged ROM. A prediction is a
  virtual address. Direct, indirect and return predictions all use this
  rule. A rejected prediction issues no bus request. Hold its fault as
  poison until consumed. Check the second page of a six-byte instruction
  independently. Preserve the instruction's starting PC across both words.
  For a redirect discard poison and drain an accepted fetch before reuse.
* D may dispatch the three arithmetic paths out to the four result slots.
  At a load, store, CALL, RET, stack-memory operation, branch, privilege
  change or map update, stop younger issue. Hold the boundary instruction
  until the arithmetic slice is empty. This conservative baseline prevents
  a younger fault or MMIO effect overtaking DIV. There is no queue for
  memory operations in this prototype. Decode may prepare translation in
  parallel but may never expose it to the bus before it becomes oldest.
* C is the only architectural write point. An older fault cancels a held
  younger memory operation. Preserve all operands on a fault. A trapped
  request reports its virtual byte address, PC, next PC, access kind,
  privilege and reason. Complete an accepted explicit operation exactly
  once, even across an interrupt. Never cancel, duplicate or retry a
  device access. Speculative fetches must never select a device. Require
  full physical cache-line identity on instruction invalidation, or flush
  the entire instruction queue on a snoop until physical tags exist.
* Resolve a branch only after older work retires in this baseline.
  Redirect invalidates younger frontend work. The execution flush pin
  cancels **all** unretired work, so never assert it for a younger
  misprediction while older results are pending. Only a committed branch
  trains prediction. Return prediction never replaces the translated read
  of the guest return stack. Trap entry must use protected storage and
  avoid any dependence on a mapped user stack or free operand slots.

## Context changes

Stop issue and drain arithmetic, translations and explicit transactions.
Kill speculative words, drain canceled replies and flush instruction state.
Save only the live private operands and the v7 architectural state. Use
the local execution reset to invalidate all 64 operand slots and the
predictor reset to clear both direction history and the return stack.
A branch flush preserves committed slots. Neither operation resets any
device. Restore privileged state first. Install the protected root and invalidate stale
translations before user admission. Keep the map for same-process threads when
appropriate, with separate saved register state. Do not reuse physical
frames until outstanding traffic and pinned DMA have drained. Kernel
drivers validate and pin buffers, then submit physical extents to CSC
lists. Map switches never reinterpret a list's physical addresses.

The [test model](../../test/split/protection.c) uses harness-supplied leaves
and host pointers to represent the sparse map. Only populated leaves
need backing. Map replacement clears the simulated directory after drain.
Neither that operation nor a lookup models hardware timing. A separate
MMU fit and protected OS process are still required. The C tests model ordering
with a simulated CSC sink. They do not implement TLB refill, privilege
entry, page loading, partial multiword restart, or physical bus timing.
