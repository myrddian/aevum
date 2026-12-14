<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0052. Buffer both SDRAM beats at half the controller rate

Run 39b failed input setup by 1.554 ns with only 0.281 ns of minimum
hold margin. A later pipeline register cannot repair an incorrect first
sample. Keep the [ordered slot and cache](0051-compact-sdram.md) and all
132 input, 92 output and 16 bidirectional bits of the controller. Change
the compact board's pin schedule. Keep the controller and PCM port at
128 MHz and the guest at 16 MHz. Register initialization completion in
the CPU domain before releasing guest reset. Cold reset clears it.

The controller drives a 64 MHz SDRAM clock. It launches commands, DQM,
write data and drive enable on odd 128 MHz ticks. The chip sees a rising
edge on even ticks. Both chips use CL2, sequential two-halfword bursts.
The [AS4C32M16SB-7 timing table](https://www.alliancememory.com/wp-content/uploads/AllianceMemory_512M_SDRAM_Bdie_AS4C32M16SB-7TXN-6TIN-7BIN__Rev1.4_June2024NK.pdf#page=22)
specifies a 10 ns minimum period and 6 ns maximum access time at CL2.
The period here is 15.625 ns. Keep the existing board flight assumptions.

Count 128 MHz ticks from chip selection during NOP. Launch ACT at tick 2
and READ or WRITE at tick 6. The chip samples these at ticks 3 and 7.
For a write launch the second beat at tick 8. For a read the chip
launches at ticks 11 and 13. Enable the input register on the next
SDRAM rising edges at ticks 13 and 15. The first sample advances to
the second register when the second sample arrives. Publish the pair
at tick 16. Transfer the completed word and acknowledgement together on
the next falling CPU edge. The guest consumes it on a rising edge. The
PCM adapter samples its own reply directly in the controller domain.

The SDC models the enabled edges. The intermediate 128 MHz edge cannot
capture DQ. Outputs cannot change on the chip sampling edge. Select the
chip one NOP ahead of the command for the inverted select path.
Refresh alternates between dies with priority over both requesters.
The longer burst can extend misses. Main RAM cache hits keep one wait.
