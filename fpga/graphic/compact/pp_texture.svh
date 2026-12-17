// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Cacheable TEX only. Track the binding per slot so a later rebind
// changes eligibility without reloading code, including reused prefixes.
logic [15:0] tex_ops, cached;
logic [2:0] source_slot [0:15];
always_ff @(posedge clk) begin
	if (reset) begin
		tex_ops <= 0;
		cached <= 0;
	end else if (cfg && ca >= 32 && ca < 64 && !ca[0]) begin
		source_slot[slot_pc] <= cd[22:20];
		tex_ops[slot_pc] <= cd[31:28] == 1;
		cached[slot_pc] <= managed[cd[22:20]];
	end else if (bind_write && ca[1:0] == 3) begin
		for (int s=0;s<16;s++)
			if (source_slot[s] == cs) cached[s] <= cd[9];
	end
end

wire simple_texture = issue_fwd.op == 1 && !offer_span && !extended_program && exports[end_pc] &&
	|(fetches & used) && !(|(used & (remaps | (fetches & ~(tex_ops & cached))))) &&
	!(|(exports & before_end));
// A PROG header starts a sequential load. Rebinding a used surface
// changes eligibility immediately, without copying or rewriting code.
logic [7:0] tex_used;
logic general_only, has_export;
always_ff @(posedge clk) begin
	if (reset || (cfg && ca == 28)) begin
		tex_used <= 0;
		general_only <= 0;
		has_export <= 0;
	end else if (cfg && ca >= 32 && ca < 64) begin
		if (!ca[0]) begin
			if (cd[31:28] == 1) tex_used[cd[22:20]] <= 1;
			if (cd[31:28] > 1 || (cd[31:28] == 1 && |cd[19:17]) || has_export)
				general_only <= 1;
		end else if (operation == 23 || operation == 26) has_export <= 1;
	end
end
wire scheduled = issue_fwd.op == 1 && !offer_span && (extended_program || |(used & remaps)) &&
	has_export && !general_only && !(|(tex_used & ~managed));
wire offer_tex = simple_texture || scheduled;
wire texture_mode = state == TEXTURED || (state == FREE && packet.valid && textured);
assign ordered = state == VECTOR || state == TEXTURED;
`ifdef PP_EIGHT
wire tex_limit = outstanding >= 8;
`else
wire tex_limit = outstanding >= 12;
`endif
assign tex_fault = state == TEXTURED && ov && ofault && !held && !sent && !skipped;
wire tex_return = state == TEXTURED && demand_rev.done;
logic stopped, sample_valid;
wire accept_sample = state == TEXTURED && (!sample_valid || demand_rev.ready);

// Use the same bound check and address adders as legacy sample and map
// requests. Hold the registered offer stable regardless of bank conflicts.
always_ff @(posedge clk) begin
	if (reset || state != TEXTURED) begin
		sample_valid <= 0;
		stopped <= 0;
	end else begin
		if (tex_return && demand_rev.fault) stopped <= 1;
		if (accept_sample) sample_valid <= rv;
	end
end
