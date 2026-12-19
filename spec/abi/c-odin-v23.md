<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# C/Odin ABI v23

ABI v23 extends [v22](c-odin-v22.md) with the protected profile of the split native CPU
([protected profile v1](../microarchitecture/protected-profile-v1.md)). Every v22 entry point keeps
its signature and behaviour. A CPU that is never given the profile behaves exactly as under v22,
except that its snapshot block is 64 words longer and those words are zero. Snapshots of a
protected machine move to [format v21](../snapshots/format-v21.md).

## Selecting the profile

```c
uint32_t cons32_cpu_configure_mmu(void *state, uint32_t ram_bytes);
```

- With a RAM size that the [RAM-size rules](../bus/memory-v5.md) accept, it selects the profile with
  a frame limit of `ram_bytes / 4096`, resets the MMU state and returns 1. The host passes the
  machine's own RAM size. `cons32_machine_state_valid` returns 0 when they differ.
- With 0 it removes the profile and returns 1, unless the loaded control store holds a word that
  only the profile accepts. It then changes nothing and returns 0.
- Any other size returns 0 and changes nothing.

The host calls it after `cons32_cpu_init` and before loading the `stack-v6-mmu` handlers, because
program loads validate the store under the current profile. `cons32_cpu_reset` and program loads
keep the selection and reset the MMU state. `cons32_cpu_init` removes it.

## Signals

`enum cons32_signal` appends nine signals after `CONS32_REFRESH_STALL_EDGES`:

| Signal | Value |
| --- | --- |
| `CONS32_MMU_FRAMES` | The frame limit, or 0 without the profile |
| `CONS32_USER_MODE` | 1 in user mode |
| `CONS32_MMU_ROOT` | ROOT |
| `CONS32_MMU_CTRL` | ENABLE |
| `CONS32_MMU_STATUS`, `CONS32_MMU_VA`, `CONS32_MMU_PC`, `CONS32_MMU_NEXT` | The trap record of the last user exit |
| `CONS32_MMU_WALK_READS` | Host-only. Page-table reads latched since reset or restore. |

## Snapshot block

`CONS32_CPU_SNAPSHOT_WORDS` is 6,088: CPU block v10. `cons32_cpu_save` writes the profile words
6,024–6,087, which are zero without the profile. `cons32_cpu_restore` accepts the zero words of a
block of format v19 or v20 that a host has extended, and restores the profile when word 6,024 is 1.

## Hosts

The Odin machine package adds `configure_mmu`, `protected`, `protection` and `step_edge`, and
`load_native` takes the handler image as an optional argument. `cons32-monitor --native GUEST
--mmu HANDLERS.c32u` runs a guest with the profile and prints the lines of the RTL bench. The
Odin microcode reader accepts the profile's context words only when asked to.
