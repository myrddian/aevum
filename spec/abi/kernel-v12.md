<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v12 · Programmable audio discovery

This extension to [kernel v11](kernel-v11.md) appends
`U32 SoundDspVersion()` at profile export index 123, after `GraphicsReturn`.
Earlier shim addresses and the kernel information block remain unchanged.

The kernel caches the full device ID at boot. Revision 1 returns 0x44535001
and revision 2 returns 0x44535002. Zero means that programmable synthesis
is unavailable. Resolve the export with `SymLookup("SoundDspVersion")` on
older kernels and treat a missing export as zero. The query needs no claim.

On the compact machine the kernel writes two probe words to RAMP_STATUS,
leaving the twelve write-one-to-clear flags untouched. Only the expected
signature permits a read of the new ID register. Build 51 can continue
using the original sound window. See the [device contract](../devices/synth-dsp-v2.md).

## Sound ownership

One task owns the synth and PCM engines together. `SoundAcquire` is still
cooperative. The kernel stores no program pointers. The device retains one
committed image across task changes. A player checks the patch ID and
generation again after acquiring sound.

On task exit or graphics HOLD, the kernel stops PCM, disables the shared
filter and requests QUIET. The next acquisition can return `KERR_BUSY`
while QUIET is pending. The idle task or a subsequent acquisition completes
RESTORE outside the scheduler lock before granting factory access. A restore
error leaves cleanup pending. A resumed player must reacquire sound, check
the installed image and restart playback explicitly. Keep a software copy
of any parameter edits needed after restart.

See [LIBSND](libsnd-v1.md#programmable-synthesis) for the guest API,
[loading rules](synth-dsp-v1.md) for persistence and
[the tools](../../toolchain/dsp/README.md) for assembling and running a patch.
