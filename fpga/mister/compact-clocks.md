<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Run 43a on the compact MiSTer board

**The full board fits. Device isolation passes. Timing remains open.**
Quartus Prime Lite 23.1std.1 build 993, fast fit, 5CSEBA6U23I7,
physical sys_top, 145 pins, zero virtual pins. The RTL is fa2eb81c.
No physical boot was attempted.

| Measurement | [42b](compact-dispatch.md) | 43a |
|---|---:|---:|
| Occupied ALMs of 41,910 | 31,617 | 31,744 |
| ALMs needed | 28,257 | 28,357 |
| Registers | 27,471 | 27,414 |
| M10Ks of 553 | 374 | 374 |
| DSPs of 112 | 60 | 60 |
| Failing setup endpoints | 334 | 70 |
| Failing recovery endpoints | 4 | 1 |
| Failing hold or removal endpoints | 0 | 0 |
| Unexpected device pairs of 155 | 1 | 0 |

The [CPU clock change](../../archive/adr/0055-compact-board-clocks.md)
keeps all four core clock rates unchanged. Run 43a also includes the
three CP changes below. The resource delta covers the whole batch.

## Command processor

- The walker reports a terminal engine failure on the existing event
  bus and holds FAILED until reset. Replay stops and COMMIT and slot
  writes return Busy. [Fault tests](../test/compact/engine_fault_test.sv)
  cover PP and blitter errors in all four phases and a successful
  corrected list after ordinary validation and opcode errors.
- Fences and completion wait for issue credit and a quiet scoreboard.
  The [issue test](../test/compact/pipeline_test.sv) holds the last
  configuration word for 60 cycles before allowing delivery.
- The controller holds checked writes with active byte enables on the
  publication edge. The registered raster base protects subsequent
  writes during handoff and scanout. The [dispatch test](../test/compact/dispatch_test.sv)
  checks both buffers, the end of the protected range and the flip.
  All 1,240 routed isolation rows pass. There is no walker to blitter
  or walker to PP path in any corner for setup or hold.

## Same-route reanalysis

Applying the [reply limit](cons32.sdc) to the fitted database changes
only the 42 RAM reply endpoints, including replicas. All 168 failing
corner measurements for those endpoints clear. The other 52 failing
corner measurements retain their exact original slack. Counts below
use each endpoint once per check at its worst corner.

| Failing destination | Original | Reanalyzed | Worst remaining slack (ns) |
|---|---:|---:|---:|
| RAM response and acknowledgement | 42 | 0 | |
| MiSTer HDMI scaler luminance and filtering | 24 | 24 | −1.023 |
| HPS RAM reset and warm reset inputs | 2 | 2 | −4.773 |
| Board LED expander inputs | 2 | 2 | −4.682 |
| Scaler reset recovery | 1 | 1 | −4.752 |
| Total | 71 | 29 | −4.773 |

The reanalysis is a timing report on the same placement. A subsequent
fit may route differently. All 42 RAM endpoints were checked at all
four corners. Worst reply slack is +4.044 ns setup and +7.760 ns hold.
The 408 external SDRAM pin checks passed with at least +1.601 ns.
The remaining reset and LED crossings need individual review. The
scaler filter paths are within the HDMI clock domain.

Both RAM configurations passed 21,518 reads and 5,134 writes with
phase assertions. The software probe completed at guest cycle
36,601,786. A full cold boot handled ver at 17,649,573. Both match
42b. The bus suite and make test passed.
