// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Hold checked writes to the page the display may still be reading. An
// indexed page is read while it is composed. The scaler reads a true-colour
// page (ADR 0071) until its own blank, so guard the page shown before this
// blank, all 3 MiB of it, until the scanout reports the switch.
logic [23:0] prior_r;
always_ff @(posedge clk)
	if(reset) prior_r<=0;
	else if(blank) prior_r<=shown_r;
wire [23:0] guard_r = picture_fwd.direct ? prior_r : shown_r;
wire [21:0] guard_words = picture_fwd.direct ? 22'd786432 : 22'd196608;
// Both raster pages are word aligned.
// Either 32-bit half may straddle a word-aligned display boundary.
wire [21:0] low = {protection_fwd.beat_index,1'b0};
wire [21:0] high = {protection_fwd.beat_index,1'b1};
wire low_hit = protection_fwd.halves[0] && (low-guard_r[23:2]) < guard_words;
wire high_hit = protection_fwd.halves[1] && (high-guard_r[23:2]) < guard_words;
// Defer grants on the blank edge until the new base has been registered.
assign protection_rev.allow = !protection_fwd.check || !(|protection_fwd.halves) ||
	(!blank && (!(picture_fwd.busy || view_pending) || !(low_hit || high_hit)));
