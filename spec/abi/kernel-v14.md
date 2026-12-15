<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v14 · Compact raster handoff

Append `I32 GraphicsYieldOnAcquire(I32 on)` at profile export index 125
after [SoundDspVersion](kernel-v13.md). Earlier indices are unchanged.

Only the compact V2 graphics owner can offer its raster. On other
profiles or for values outside 0 and 1 the call returns KERR_INVALID.
A non-owner, a borrower or an owner enabling the offer without
GraphicsRestores(1) receives KERR_NOT_FOUND. Success returns zero.
Zero cancels a pending offer. One permits a single successful claim
while the owner remains restoring. The offer ends on owner exit.

GraphicsAcquire checks the usual exclusion conditions. A transfer
consumes the offer, changes owner and epoch, waits for the old device
work to settle and selects the borrower's console. The owner receives
the existing type-9 lent event. No working bank is zeroed or saved.
The lender must cease device access and retain its data in RAM.

[GraphicsReturn](kernel-v11.md) or borrower exit restores the saved
display controls and returns ownership synchronously. The epoch changes
again and the lender receives the returned event. Check GraphicsEpoch
and GraphicsOwned to recover from dropped events. The lender must
restore its session, rebind resources, repaint and explicitly offer
another handoff. If the lender exits, the borrower keeps its claim
until exit. GraphicsLend(1), HOLD and resume remain unavailable.
