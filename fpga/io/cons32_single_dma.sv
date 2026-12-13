// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_single_dma (
	input logic clk, clear_progress, dispatch, step,
	input logic [31:0] rdata,
	input logic [31:2] desc_base,
	input logic [7:0] descriptor,
	output wire [31:2] base_word,
	output wire [18:0] offset,
	output logic [18:0] progress,
	output wire read_payload, write_payload, last_write
);
	typedef enum logic [2:0] {SOURCE, DESTINATION, LENGTH, DIRECTION, READ_WORD, WRITE_WORD} phase_t;
	phase_t phase;
	logic [31:2] first_word, second_word;
	logic [18:0] word_count;
	logic reverse_copy;

	assign read_payload = phase == READ_WORD;
	assign write_payload = phase == WRITE_WORD;
	wire transfer = read_payload || write_payload;
	assign last_write = write_payload && progress + 1'b1 == word_count;
	assign base_word = !transfer ? desc_base : (write_payload ^ reverse_copy) ? second_word : first_word;
	assign offset = transfer ? progress : {9'd0,descriptor,phase[1:0]};

	// Dispatch initializes the phase before the dispatcher selects our request.
	always_ff @(posedge clk) begin
		if (clear_progress || dispatch) progress <= 0;
		else if (step && write_payload) progress <= progress + 1'b1;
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
			READ_WORD: phase <= WRITE_WORD;
			WRITE_WORD: phase <= READ_WORD;
			default: ;
		endcase
	end
endmodule
