// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cp_store (
	input logic clk, reset, swap, active,
	input logic host_req, host_commit,
	input logic [12:0] host_index,
	input logic [3:0] host_be,
	input logic [31:0] host_data,
	output logic host_ready, initialized, copying,
	output logic [31:0] host_q,
	input logic [12:0] va, ea,
	output logic [31:0] vq, eq
);
	logic [12:0] pos;
	logic edit, inherit;
	wire begin_edit = initialized && !edit && !inherit && host_req && !swap;
	wire [12:0] index = (begin_edit || edit) ? host_index : pos;
	logic [31:0] aq [0:1], bq [0:1];
	logic owner;
	(* ramstyle="M10K, no_rw_check" *) logic dirty [0:5119];
	logic touched;
	wire ahead = copying && host_index >= pos;
	wire [31:0] current = bq[active];
	wire written = edit && host_commit && !reset && |host_be;
	wire mirror = inherit && !touched;
	wire [31:0] old_word = ahead && !touched ? current : bq[!active];
	logic [31:0] merged;
	assign host_q = old_word;
	assign host_ready = edit;
	assign vq = aq[!owner];
	assign eq = aq[owner];

	always_comb begin
		for (int k=0;k<4;k++)
			merged[k*8+:8] = host_be[k] ? host_data[k*8+:8] : old_word[k*8+:8];
	end
	// The two walkers use port B of opposite banks. Port A edits or copies.
	genvar i;
	generate
	for (i=0;i<2;i++) begin : bank
		wire [12:0] walk = active == i[0] ? ea : va;
		wire enable = !initialized || ((written || mirror) && active != i[0]);
		wire [31:0] data = !initialized ? 32'd0 : mirror ? current : merged;
		// No walker consumes a colliding edit. The edit result is ignored on writes.
		`ifdef CONS32_QUARTUS
		altsyncram #(
			.operation_mode("BIDIR_DUAL_PORT"), .intended_device_family("Cyclone V"),
			.ram_block_type("M10K"), .width_a(32), .width_b(32),
			.widthad_a(13), .widthad_b(13), .numwords_a(5120), .numwords_b(5120),
			.address_reg_b("CLOCK0"), .indata_reg_b("CLOCK0"), .wrcontrol_wraddress_reg_b("CLOCK0"),
			.outdata_reg_a("UNREGISTERED"), .outdata_reg_b("UNREGISTERED"),
			.read_during_write_mode_mixed_ports("DONT_CARE")
		) mem (
			.clock0(clk), .address_a(index), .data_a(data), .wren_a(enable), .q_a(bq[i]),
			.address_b(walk), .data_b(32'b0), .wren_b(1'b0), .q_b(aq[i])
		);
		`else
		logic [31:0] ram [0:5119];
		always_ff @(posedge clk) begin
			aq[i] <= ram[walk];
			if (enable)
				ram[index] <= data;
			else
				bq[i] <= ram[index];
		end
		`endif
	end
	endgenerate
	always_ff @(posedge clk) begin
		owner <= active;
		touched <= dirty[index];
		if (!initialized || inherit)
			dirty[index] <= 0;
		else if (written && ahead)
			dirty[index] <= 1;
		if (reset) begin
			initialized <= 0;
			copying <= 0;
			pos <= 0;
			edit <= 0;
			inherit <= 0;
		end else begin
			edit <= begin_edit || (edit && host_req && !host_commit);
			// A swap restarts the copy: read word 0 before the first mirror.
			inherit <= copying && !swap && !begin_edit && !edit && !inherit;
			if (!initialized || inherit) begin
				pos <= pos + 1'b1;
				if (pos == 5119) begin
					initialized <= 1;
					copying <= 0;
					pos <= 0;
				end
			end
			if (swap) begin
				pos <= 0;
				copying <= 1;
			end
		end
	end
endmodule
