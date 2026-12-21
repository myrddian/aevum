<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# C/Odin ABI v23

ABI v23 extends [v22](c-odin-v22.md) with two additions: the I/O adapter, below, and the protected profile of the split native CPU
([protected profile v1](../microarchitecture/protected-profile-v1.md)). Every v22 entry point keeps
its signature and behaviour. A CPU that is never given the profile behaves exactly as under v22,
except that its snapshot block is 64 words longer and those words are zero. Snapshots of a
protected machine move to [format v22](../snapshots/format-v22.md).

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
block of format v19 to v21 that a host has extended, and restores the profile when word 6,024 is 1.

## Hosts

The Odin machine package adds `configure_mmu`, `protected`, `protection` and `step_edge`, and
`load_native` takes the handler image as an optional argument. `cons32-monitor --native GUEST
--mmu HANDLERS.c32u` runs a guest with the profile and prints the lines of the RTL bench. The
Odin microcode reader accepts the profile's context words only when asked to.

## The I/O adapter

The [peripherals v15](../devices/mmio-v15.md) adapter is the host side of [ADR 0074](../../archive/adr/0074-scsi-style-io-adapter.md). Every machine's snapshot moves to [format v21](../snapshots/format-v21.md).

The C model still holds no file or transport. It posts a block request for a host medium; the
host reads or writes its own image and replies between edges.

### Device state

Every payload ends with the adapter part of format v21, `CONS32_ADAPTER_BYTES` (1,280) bytes.

| Selection | Size | Adapter part at |
| --- | ---: | ---: |
| V1 | `CONS32_DEVICE_BYTES`, 40,295,552 | `CONS32_ADAPTER_OFFSET`, 40,294,272 |
| V2 | `CONS32_DEVICE_V2_BASE_BYTES` + I + M + 2 × O + V + 1,280 | after VRAM |

The V2 array is 53,096,576 bytes at the minimum sizes. `cons32_devices_bytes` reports the new
sizes. A device reset clears the adapter's registers, sense and request and keeps its slots.

### Media

```c
#define CONS32_ADAPTER_READ UINT32_C(1)
#define CONS32_ADAPTER_WRITE UINT32_C(2)
#define CONS32_MEDIUM_READ_ONLY UINT32_C(1)
#define CONS32_MEDIUM_HOST UINT32_C(2)
#define CONS32_MEDIUM_ATTENTION UINT32_C(4)
uint32_t cons32_adapter_mount(uint8_t *state, uint32_t target, uint32_t sectors, uint32_t flags);
uint32_t cons32_adapter_request(const uint8_t *state, uint32_t *target, uint32_t *lba,
                                uint32_t *tag, uint8_t *write_block);
uint32_t cons32_adapter_reply(uint8_t *state, uint32_t target, uint32_t lba, uint32_t tag,
                              uint32_t success, const uint8_t *read_block);
uint32_t cons32_adapter_slot(const uint8_t *state, uint32_t target, uint32_t *sectors,
                             uint32_t *flags);
```

All four return 0 on a machine without the adapter, the compact MiSTer profile.

- **Mount** gives slot `target`, 0 to 9, a host medium of `sectors` blocks of 512 bytes, read-only
  when `flags` is `CONS32_MEDIUM_READ_ONLY`, and latches a unit attention on it. With `sectors`
  and `flags` zero it leaves the slot empty. A mount on slot 0 replaces the resident medium until
  the next mount there. Mount is refused while STATE is busy or data, for a target above 9 or for
  other flags.
- **Request** reports the block step the adapter waits for, `CONS32_ADAPTER_READ` or
  `CONS32_ADAPTER_WRITE`, with its target, LBA and tag, or returns 0. For a write it copies the
  512-byte block to `write_block` when that is not NULL.
- **Reply** answers the request: with `success` 1 a read copies `read_block` into the buffer, and
  with `success` 0 the command ends with MEDIUM ERROR. It returns 1 when target, LBA and tag match
  the pending request and 0, changing nothing, otherwise. The adapter goes on at the next edge.
- **Slot** reports a slot's block count and its flags: `READ_ONLY`, `HOST` for a host medium and
  `ATTENTION` while a unit attention is pending. Slot 0 without a host medium reports the resident
  65,536 blocks.

### Running

`cons32_machine_run` and `cons32_machine_run_watched_profile` end at the edge that posts a
request, so a host answers each block at the same edge in every run. A run that starts with a
request pending runs on to its budget while the adapter waits, so a host can hold its medium. `cons32_machine_step` and its profile variant run the edge regardless;
the adapter simply waits. A host answers the request and calls the run again for the rest of its
budget.

### Version check

`cons32_cpu_abi_version()` reports 23 and `CONS32_ABI_VERSION` is 23. The Odin bindings add
`ADAPTER_OFFSET`, `ADAPTER_BYTES`, the five constants and the four procedures, and `DEVICE_BYTES`
takes its new value. A host built for v22 is not compatible: its device buffer is too small.
