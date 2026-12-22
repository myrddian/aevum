<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v20 · Mounted disks

Extends [v19](kernel-v19.md) and implements the disk portion of
[ADR 0074](../../archive/adr/0074-scsi-style-io-adapter.md). Rebuild all callers of DiskRead.

## Disk

`int32_t DiskRead(uint32_t target, uint32_t lba, uint8_t *buf)` reads one 512-byte sector
under the file system lock. The protected service takes the same three arguments and copies
the sector to writable user memory. No raw write service is exported. Target `DISK_ROOT`
(0xffffffff) selects the system volume. An invalid target or out-of-range sector returns
KERR_INVALID. A valid target absent at boot returns KERR_NOT_FOUND. The shell command
`run FSCK` checks the root by default and accepts a decimal target 0–9.

The kernel probes targets at boot. If 1 is ready it supplies / and 0 mounts at /BOOT.
Otherwise 0 supplies /. Target 2 mounts at /HOME and targets 3 through 9 at /DISK3
through /DISK9. Each mounted name hides any root entry of that name. Unmounted names are
ordinary entries. Paths are canonicalized before selecting a volume. A rename cannot cross
volumes. Each operation selects the volume before using the shared FAT cache.

A UNIT ATTENTION invalidates the directory cache and marks the affected medium stale.
Before using its next cluster the kernel refreshes capacity, reports the media change
and reloads its FAT. A change during a transfer aborts the operation without replaying
writes. A swap does not reassign the system root.

On a machine with system COPY, the driver waits for a terminal event and checks the
final word count. A terminal SeqStatus or SeqWait result for a completed COPY includes
its final progress, even when the last word moves during the bank reads. The driver
never submits a second transfer to compensate for a partial status sample.

## Images

`make CC=clang split-images` builds the native disk loader boot0.rom, MMU microcode
boot1.rom, boot0.vhd containing /KERNEL, system0.vhd with the system files and an
empty formatted user0.vhd. Use fresh build images for testing. Preserve personal media
when updating a system. The loader reads target 0 and also tries /KERNEL.OLD on failure.
A single system disk with /KERNEL in its root works without targets 1 and 2.

The [adapter interface](../devices/mmio-v15.md#system-disk-copy) defines multi-sector
transfers and the compact fallback. New media and in-flight adapter jobs cannot be
restored from snapshots.
