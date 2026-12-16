// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cons32_csc_sound (
	input wire clk_c,clk_g,clk_m,guest_reset,
	output wire signed [15:0] left,right,
	input wire [15:0] mmio_addr,
	input wire [31:0] mmio_wdata,
	input wire [3:0] mmio_lanes,
	input wire mmio_write,
	input wire slot1_sel,
	output logic [31:0] slot1_rdata,
	output logic [1:0] slot1_status,
	output logic snd_aux_irq5,
	output wire pcm_valid,
	output wire pcm_write,
	output wire [15:0] pcm_word,
	output wire [31:0] pcm_wdata,
	input wire pcm_accept,
	input wire pcm_reply,
	input wire [31:0] pcm_rdata
);
	wire ready,fault;
	wire [31:0] data;
	wire [2:0] reason;
	logic pending;
	wire request=slot1_sel || pending;
	always_ff @(posedge clk_c) pending<=!guest_reset && request && !ready;
	cons32_audio_endpoint audio (.clk(clk_c),.dsp_clk(clk_g),.clk_mem(clk_m),.reset(guest_reset),
		.request,.write(mmio_write),.offset({mmio_addr[9:0],2'b0}),.data(mmio_wdata),
		.ready,.error(fault),.irq(snd_aux_irq5),.refusal(reason),.rdata(data),.left,.right,
		.aux_valid(pcm_valid),.aux_write(pcm_write),.aux_word(pcm_word),.aux_data(pcm_wdata),
		.aux_accept(pcm_accept),.aux_reply(pcm_reply),.aux_q(pcm_rdata));
	cons32_csc_reply response (.clk(clk_c),.reset(guest_reset),.complete(request && ready),
		.fault,.reason,.data,.status(slot1_status),.rdata(slot1_rdata));
endmodule

module cons32_csc_graphics (
	input wire clk_c,clk_g,cold,guest_reset,
	output v2_review_pkg::ddram_fwd_t ddram_fwd,
	input v2_review_pkg::ddram_rev_t ddram_rev,
	output v2_review_pkg::scaler_fwd_t scaler_fwd,
	input v2_review_pkg::scaler_rev_t scaler_rev,
	input wire [15:0] mmio_addr,
	input wire [31:0] mmio_wdata,
	input wire [3:0] mmio_lanes,
	input wire mmio_write,
	input wire slot0_sel,
	output logic [31:0] slot0_rdata,
	output logic [1:0] slot0_status,
	output logic gfx_aux_irq6,
	output logic gfx_aux_irq9,
	output logic gfx_aux_irq10,
	output logic gfx_aux_initialized
);
	// Only compact legacy graphics uses canonical addresses internally.
	wire [15:0] displacement={1'b0,mmio_addr[12:0],2'b0};
	logic [31:0] address;
	always_comb case (mmio_addr[15:13])
		0: address={16'hf005,displacement};
		1: address={20'hf005c,displacement[11:0]};
		2: address=32'hf005c010;
		3: address={16'hf025,2'b10,displacement[13:0]};
		4: address=mmio_addr[0] ? 32'hf005c0a0 : 32'hf005c09c;
		5: address={16'hf026,displacement};
		default: address=32'hf0270000;
	endcase
	wire ready,fault;
	wire [2:0] reason;
	wire [31:0] data;
	logic pending;
	wire request=slot0_sel || pending;
	wire [1:0] command=!request ? 0 : mmio_write ? 2 : 1;
	always_ff @(posedge clk_c) pending<=!guest_reset && request && !ready;
	cons32_video_port video (.clk(clk_g),.cpu_clk(clk_c),.power_reset(cold),.machine_reset(guest_reset),
		.command,.address,.lanes(mmio_lanes),.wdata(mmio_wdata),.selected(),.ready,.fault,.reason,.rdata(data),
		.initialized(gfx_aux_initialized),.irq6(gfx_aux_irq6),.irq9(gfx_aux_irq9),.irq10(gfx_aux_irq10),
		.ddram_fwd,.ddram_rev,.scaler_fwd,.scaler_rev);
	cons32_csc_reply response (.clk(clk_c),.reset(guest_reset),.complete(request && ready),
		.fault,.reason,.data,.status(slot0_status),.rdata(slot0_rdata));
endmodule
