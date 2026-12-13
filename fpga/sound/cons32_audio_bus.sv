// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_audio_bus (
	input logic clk, clk_mem, cold, reset, advance, guest_edge,
	input logic [8:0] device_events,
	input logic [31:0] pcm_ingress,
	output wire frame,
	output wire [17:0] sample_phase,
	input logic [1:0] command,
	input logic [31:0] address, wdata,
	input logic [3:0] lanes,
	output wire selected, irq,
	output logic error,
	output logic [2:0] reason,
	output wire [31:0] rdata,
	output wire signed [15:0] left, right,
	output wire aux_valid, aux_write, aux_urgent,
	output wire [18:0] aux_word,
	output wire [31:0] aux_data,
	input logic aux_accept, aux_reply, aux_other,
	input logic [31:0] aux_q
);
	wire synth = address[31:12] == 20'hf005b;
	wire irq_regs = address[31:4] == 28'hf005a00 && address[3:0] < 12;
	assign selected = synth || irq_regs;
	wire sound_error, event_irq, seek, ram_wr, ram_rd, samples_ready;
	wire [2:0] sound_reason;
	wire [31:0] sound_q, ram_q;
	wire [18:0] cursor;
	wire [20:0] point[8];
	wire [7:0] playing, wide;
	wire [15:0] samples[8];
	cons32_sound sound (.clk, .clk_mem, .guest_edge, .reset, .advance,
		.cmd(synth ? command : 2'd0), .offset(address[11:0]),
		.lanes, .data(wdata), .ram_q, .ingress(pcm_ingress), .sample_phase, .readback(sound_q), .error(sound_error),
		.refusal(sound_reason), .cursor, .seek, .ram_wr, .ram_rd, .frame, .sound_irq(event_irq),
		.point, .playing, .wide, .samples, .samples_ready, .left, .right);
	cons32_sound_memory storage (.clk_mem, .cold, .guest_edge, .seek, .ram_wr, .ram_rd, .frame,
		.cursor, .data(wdata), .point, .playing, .wide, .ram_q, .samples, .samples_ready,
		.aux_valid, .aux_write, .aux_urgent, .aux_word, .aux_data, .aux_accept, .aux_reply, .aux_other, .aux_q);

	logic [8:0] pending;
	logic [8:0] enables;
	wire [1:0] regno = address[3:2];
	always_comb begin
		error = synth ? sound_error : irq_regs && (address[1:0] != 0 || lanes == 0 || command == 3);
		reason = synth ? sound_reason : 0;
		if (irq_regs && !error && command != 0) begin
			if (lanes != 15) reason = 2;
			else if ((regno == 0 && command == 2) || (regno == 2 && command == 1)) reason = 1;
		end
	end
	wire irq_write = advance && irq_regs && command == 2 && !error && reason == 0;
	always_ff @(posedge clk) begin
		if (reset) begin
			pending <= 0;
			enables <= 0;
		end else if (advance) begin
			pending <= (pending & ~(irq_write && regno == 2 ? wdata[8:0] : 9'd0)) |
			           device_events | {3'd0,event_irq,5'd0};
			if (irq_write && regno == 1) enables <= wdata[8:0];
		end
	end
	assign irq = |(pending & enables);
	wire [31:0] refusal_data = {{8{lanes[3]}},{8{lanes[2]}},{8{lanes[1]}},{8{lanes[0]}}};
	wire [31:0] irq_q = regno == 0 ? {23'd0,pending} : {23'd0,enables};
	assign rdata = command != 1 || error ? 0 : reason != 0 ? refusal_data : synth ? sound_q : irq_q;
endmodule
