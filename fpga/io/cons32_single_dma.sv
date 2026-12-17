// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_single_dma #(parameter integer BURST_BITS=0, parameter bit FIXED_ENDPOINTS=0) (
	input logic clk, clear_progress, dispatch, step,
	input logic [31:0] rdata,
	input logic [31:2] desc_base,
	input logic [7:0] descriptor,
	output wire [31:2] base_word,
	output wire [18:0] offset,
	output logic [18:0] progress,
	output wire read_payload, write_payload, last_write, burst,
	output wire [31:0] burst_dst
);
	typedef enum logic [2:0] {SOURCE, DESTINATION, LENGTH, DIRECTION, READ_WORD, WRITE_WORD} phase_t;
	phase_t phase;
	logic [31:2] first_word, second_word;
	logic [18:0] word_count;
	logic reverse_copy;
	// On dispatch rdata contains the COPY operand. Apply its flags to
	// the effective read/write roles after any direction exchange.
	logic fixed_source, fixed_destination;
	always_ff @(posedge clk) begin
		if (clear_progress) {fixed_destination,fixed_source} <= 0;
		else if (dispatch) {fixed_destination,fixed_source} <= FIXED_ENDPOINTS ? rdata[9:8] : 2'b0;
	end

	assign read_payload = phase == READ_WORD;
	assign write_payload = phase == WRITE_WORD;
	wire transfer = read_payload || write_payload;
	// COPY direction exchanges the endpoints. Require BOTH addresses to
	// describe aligned, complete physical RAM lines before grouping them.
	// Invalid, short, unaligned and device transfers retain scalar ordering.
	wire [30:0] a={1'b0,first_word}+{12'd0,progress};
	wire [30:0] b={1'b0,second_word}+{12'd0,progress};
	// A line is one paired operation. The CSC supplies one completion
	// after the write and its snoop, or a fault on either endpoint.
	assign burst_dst=reverse_copy ? {a[29:0],2'b0} : {b[29:0],2'b0};
	assign burst=BURST_BITS>=4 && read_payload && !fixed_source && !fixed_destination &&
		a[1:0]==0 && b[1:0]==0 &&
		({a,2'b00} >> BURST_BITS)==0 && ({b,2'b00} >> BURST_BITS)==0 &&
		word_count>=4 && progress<=word_count-19'd4;
	wire [18:0] next_progress=progress+(burst ? 19'd4 : 19'd1);
	wire commits_words=write_payload || burst;
	assign last_write = commits_words && next_progress == word_count;
	assign base_word = !transfer ? desc_base : (write_payload ^ reverse_copy) ? second_word : first_word;
	wire fixed_word = (read_payload && fixed_source) || (write_payload && fixed_destination);
	assign offset = transfer ? (fixed_word ? 19'd0 : progress) : {9'd0,descriptor,phase[1:0]};

	// Dispatch initializes the phase before the dispatcher selects our request.
	always_ff @(posedge clk) begin
		if (clear_progress || dispatch) progress <= 0;
		else if (step && commits_words) progress <= next_progress;
		if (dispatch) phase <= SOURCE;
		else if (step) case (phase)
			SOURCE: begin
				first_word <= rdata[31:2];
				phase <= DESTINATION;
			end
			DESTINATION: begin
				second_word <= rdata[31:2];
				phase <= LENGTH;
			end
			LENGTH: begin
				word_count <= rdata[18:0];
				phase <= DIRECTION;
			end
			DIRECTION: begin
				reverse_copy <= rdata[0];
				phase <= READ_WORD;
			end
			READ_WORD: if (!burst) phase <= WRITE_WORD;
			WRITE_WORD: phase <= READ_WORD;
			default: ;
		endcase
	end
endmodule
