// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One radix-4 digit per edge. Start at E0, precompute 3D at E1,
// iterate at E2..E17, correct the sign at E18. The issuer reserves
// a completion slot and traps zero divisors before issuing.
module cons32_radix4 (
	input wire clk, clear, start,
	input wire [1:0] tag,
	input wire signed_mode, modulo,
	input wire [31:0] x, y,
	output wire busy,
	output logic done,
	output logic [1:0] result_tag,
	output logic [31:0] value
);
	typedef enum logic [1:0] {IDLE, MULTIPLES, STEP, SIGN} state_t;
	state_t state;
	assign busy=state!=IDLE;

	logic [31:0] quotient, residue, divisor;
	logic [33:0] triple;
	logic [3:0] digit;
	logic negate, want_mod;
	wire sx=signed_mode && x[31];
	wire sy=signed_mode && y[31];
	wire [33:0] trial={residue,quotient[31:30]};
	wire [34:0] sub1={1'b0,trial}-{3'b0,divisor};
	wire [34:0] sub2={1'b0,trial}-{2'b0,divisor,1'b0};
	wire [34:0] sub3={1'b0,trial}-{1'b0,triple};
	wire [1:0] q_digit=!sub3[34] ? 3 : !sub2[34] ? 2 : !sub1[34] ? 1 : 0;
	wire [31:0] magnitude=want_mod ? residue : quotient;

	always_ff @(posedge clk) begin
		done<=0;
		if (clear) state<=IDLE;
		else case (state)
			IDLE: if (start) begin
				result_tag<=tag;
				quotient<=sx ? -x : x;
				divisor<=sy ? -y : y;
				negate<=modulo ? sx : sx^sy;
				want_mod<=modulo;
				state<=MULTIPLES;
			end
			MULTIPLES: begin
				triple<={2'b0,divisor}+{1'b0,divisor,1'b0};
				residue<=0;
				digit<=0;
				state<=STEP;
			end
			STEP: begin
				case (q_digit)
					3: residue<=sub3[31:0];
					2: residue<=sub2[31:0];
					1: residue<=sub1[31:0];
					0: residue<=trial[31:0];
				endcase
				quotient<={quotient[29:0],q_digit};
				digit<=digit+4'd1;
				if (&digit) state<=SIGN;
			end
			SIGN: begin
				value<=negate ? -magnitude : magnitude;
				done<=1;
				state<=IDLE;
			end
		endcase
	end
endmodule
