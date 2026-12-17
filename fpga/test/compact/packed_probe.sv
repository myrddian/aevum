// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One combinational candidate lane. Test only. No PP configuration,
// issue ports, predicate or bypass assumptions. FAMILY selects the
// highest included family for independent area experiments.
module packed_probe #(
	parameter int FAMILY = 3
) (
	input logic [31:0] a, b, c,
	input logic [1:0] mode,
	input logic signed_mode,
	input logic [3:0] op,
	output logic [31:0] result
);
	wire [31:0] values [0:2];
	genvar m, i;
	generate for (m=0; m<3; m++) begin : modes
		localparam integer W = 4 << m;
		localparam integer N = 32 / W;
		wire [31:0] fields;
		wire [31:0] terms [0:N-1];
		logic [31:0] dot;
		always_comb begin
			dot = c;
			for (int j=0; j<N; j++) dot = dot + terms[j];
		end
		for (i=0; i<N; i++) begin : element
			wire [W-1:0] x = a[W*i+:W];
			wire [W-1:0] y = b[W*i+:W];
			wire [W-1:0] z = c[W*i+:W];
			wire signed [W:0] lhs = {signed_mode && x[W-1], x};
			wire signed [W:0] rhs = {signed_mode && y[W-1], y};
			wire signed [W:0] sum = op[0] ? lhs-rhs : lhs+rhs;
			wire [W-1:0] max_value = {!signed_mode, {(W-1){1'b1}}};
			wire [W-1:0] min_value = {signed_mode, {(W-1){1'b0}}};
			wire signed [2*W+1:0] product = lhs * rhs;
			assign terms[i] = 32'(product);
			logic [W-1:0] value;
			always_comb begin
				value = sum[W-1:0];
				case (op)
					2: value = {W{lhs < rhs}};
					3: value = z[W-1] ? x : y;
					4: if (FAMILY >= 1) value = lhs < rhs ? x : y;
					5: if (FAMILY >= 1) value = lhs > rhs ? x : y;
					6: if (FAMILY >= 1) value = lhs < 0 ? -x : x;
					8,9: if (FAMILY >= 1) begin
						if (signed_mode && sum[W] != sum[W-1])
							value = sum[W] ? min_value : max_value;
						else if (!signed_mode && sum[W])
							value = op[0] ? min_value : max_value;
					end
					10: if (FAMILY >= 2) value = x << y;
					11: if (FAMILY >= 2) value = x >> y;
					12: if (FAMILY >= 2) value = $signed(x) >>> y;
					13: if (FAMILY >= 3) value = product[W-1:0];
					14: if (FAMILY >= 3) value = product[W-1:0] + z;
					default: value = sum[W-1:0];
				endcase
			end
			assign fields[W*i+:W] = value;
		end
		assign values[m] = FAMILY >= 3 && op == 15 ? dot : fields;
	end endgenerate
	assign result = mode == 0 ? values[0] : mode == 1 ? values[1] : values[2];
endmodule
