<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# C/Odin ABI v23

ABI v23 extends [v22](../abi/c-odin-v22.md) with the I/O adapter of
[peripherals v15](../devices/mmio-v15.md), the host side of
[ADR 0074](../../archive/adr/0074-scsi-style-io-adapter.md). Every v22 entry point keeps its signature.
Snapshots move to [format v21](../snapshots/format-v21.md).

The C model still holds no file or transport. It posts a block request for a host medium; the
host reads or writes its own image and replies between edges.

## Device state

Every payload ends with the adapter part of format v21, `CONS32_ADAPTER_BYTES` (1,280) bytes.

| Selection | Size | Adapter part at |
| --- | ---: | ---: |
| V1 | `CONS32_DEVICE_BYTES`, 40,295,552 | `CONS32_ADAPTER_OFFSET`, 40,294,272 |
| V2 | `CONS32_DEVICE_V2_BASE_BYTES` + I + M + 2 × O + V + 1,280 | after VRAM |

The V2 array is 53,096,576 bytes at the minimum sizes. `cons32_devices_bytes` reports the new
sizes. A device reset clears the adapter's registers, sense and request and keeps its slots.

## Media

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

## Running

`cons32_machine_run` and `cons32_machine_run_watched_profile` end at the edge that posts a
request, so a host answers each block at the same edge in every run. A run that starts with a
request pending runs on to its budget while the adapter waits, so a host can hold its medium. `cons32_machine_step` and its profile variant run the edge regardless;
the adapter simply waits. A host answers the request and calls the run again for the rest of its
budget.

## Version check

`cons32_cpu_abi_version()` reports 23 and `CONS32_ABI_VERSION` is 23. The Odin bindings add
`ADAPTER_OFFSET`, `ADAPTER_BYTES`, the five constants and the four procedures, and `DEVICE_BYTES`
takes its new value. A host built for v22 is not compatible: its device buffer is too small.
