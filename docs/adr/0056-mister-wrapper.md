<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0056. Register compact board status and balance scaler arithmetic

Run 43a left 24 setup failures in the MiSTer HDMI scaler, three
reset checks and two LED setup checks after the SDRAM reply analysis.
Preserve the original template checkout and change only the compact
board build. Reject an unexpected scaler source before modifying it.

## HDMI and input video

Split the adaptive luminance maximum over stages C3 and C4. Capture
the maximum of red and green together with blue from the same pixel.
Compare those bytes on the following edge. Preserve vertical priority
and hold the last pair when neither filter requests adaptation.

In the horizontal filter store the three signed 19-bit sums at C10
and apply the existing bound function in the nearest and polyphase
branches at C11. Keep the same truncation, write enable and line address.
This keeps every scaler mode and the same output edge. Both filter
paths remain single-cycle paths at each stage. Use standard effort
to allow the fitter to optimize the complete board.

## Board synchronizer contract

The compact emu wrapper owns one internal eight-bit interface to
cons32_board_sync. All signals are one bit. This adds five internal
inputs and three internal outputs. The machine bus and package pins
are unchanged. No standalone virtual pins are used.

| Signal | Direction | Owner and consumer |
|---|---|---|
| cpu_clk | In | 16 MHz board PLL output to status capture and machine reset |
| clk_50 | In | Board reference to the LED receiver |
| reset_request | In | Host reset level to the pulse catcher |
| user_active | In | Initialized and loaded machine in phase three |
| disk_active | In | Host disk request or acknowledgement |
| board_reset | Out | CPU-clocked level to the machine and input reset logic |
| user_led | Out | Synchronized status to LED_USER |
| disk_led | Out | Synchronized activity to LED_DISK bit zero, bit one held low |

For example, a high disk read request at a rising CPU edge sets the
source register. The next two rising board edges carry this level to
the output. The two indicators power up dark. Reset starts asserted.
These are continuous levels with no READY, completion, stall or fault
channel. All intermediate state stays inside the synchronizer.

## Reset and indicators

The 50 MHz host can assert reset for 40 ns, less than a CPU period.
Asynchronously preset two local registers and shift the request out
on CPU edges. A second pair samples the resulting level. Only its
registered output can drive the machine. In the scaler, assert input
reset asynchronously and release it through two input video edges.
Only the host request to the raw asynchronous controls is excluded
from synchronous timing. Check the register chains and downstream
recovery and removal normally.

The template already samples the host reset through two registers
on the 64 MHz memory interface. Each LED has a registered source in
the CPU domain and two stages on the 50 MHz expander clock. These
are independent levels, with no coherent word or transfer handshake.
Limit the routing and register delay into the first sampling registers
to 12 ns, below both receiving periods. Even a 40 ns request spans
a full sampling period after this allowance. Retain the hold checks,
second-stage setup checks and normal timing into the expander.
No clock group, scaler pixel path or device bus is excluded.
