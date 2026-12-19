// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Page-table reads issued during each user residency, printed when it ends.
// Walks start only on user misses, and a privilege change cancels the request.
	int unsigned walk_reads;
	always @(posedge cpu_clk) if (!machine.reset) begin
		assert(!(machine.soc.cpu.walk_accept && (machine.soc.cpu.leave || !machine.soc.cpu.user_mode)));
		if (machine.soc.cpu.leave) begin
			$display("MMU walks %0d", walk_reads);
			walk_reads<=0;
		end else if (machine.soc.cpu.walk_accept) walk_reads<=walk_reads+1;
	end
