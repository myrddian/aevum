// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module risk_refill (
	`include "refill_inner.svh"
);
	typedef enum logic [2:0] {IDLE, LOOK, MISS, FILL, READOUT} state_t;
	state_t state;
	(* ramstyle = "M10K, no_rw_check" *) logic [63:0] line [0:15];
	logic [63:0] q;
	logic [23:0] addr;
	logic [16:0] tag;
	logic [3:0] position;
	logic wide, cached, stale;
	assign base = {addr[23:7], 4'd0};
	assign ready = state == IDLE;
	assign request = state == MISS;
	wire [63:0] shifted = q >> {addr[2:0], 3'b0};

	always_ff @(posedge clk) begin
		q <= line[addr[6:3]];
		if (state == FILL && give)
			line[position] <= data;
	end
	always_ff @(posedge clk) begin
		done <= 0;
		failed <= 0;
		if (reset) begin
			state <= IDLE;
			cached <= 0;
		end else begin
			if (invalidate)
				cached <= 0;
			case (state)
				IDLE: if (read) begin
					addr <= address;
					wide <= half;
					state <= LOOK;
				end
				LOOK: state <= cached && !invalidate && tag == addr[23:7] ? READOUT : MISS;
				MISS: if (taken) begin
					stale <= invalidate;
					cached <= 0;
					position <= 0;
					state <= FILL;
				end
				FILL: begin
					if (invalidate)
						stale <= 1;
					if (fault) begin
						state <= IDLE;
						done <= 1;
						failed <= 1;
					end else if (give) begin
						position <= position + 1'b1;
						if (&position) begin
							tag <= addr[23:7];
							cached <= !(stale || invalidate);
							state <= LOOK;
						end
					end
				end
				READOUT: if (invalidate)
					state <= MISS;
				else begin
					value <= wide ? shifted[15:0] : {8'b0, shifted[7:0]};
					done <= 1;
					state <= IDLE;
				end
				default: state <= IDLE;
			endcase
		end
	end
endmodule
