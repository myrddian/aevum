// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Two independent MMIO banks. Grant only one word from one bank at a time.
// A stalled bus beat pins its owner until completion. CPU requests have priority.
module cons32_dual_cpu_port (
	input logic clk, reset, advance, terminal_edge, cpu_busy_next, ready, bus_fault,
	input logic [1:0] cpu_command, cpu_waited,
	input logic [31:0] cpu_address, cpu_data, rdata,
	input logic [3:0] cpu_lanes,
	output logic list_owner,
	output wire cpu_hold, prefetch_hold, cpu_ready, cpu_error, event_irq,
	output wire [2:0] refusal,
	output wire [31:0] cpu_rdata, address, wdata,
	output wire [1:0] command, waited,
	output wire [3:0] lanes
);
	wire [1:0] cmd[2];
	wire [31:0] addr[2], payload[2], reply[2];
	wire [2:0] status[2];
	wire [1:0] events;
	wire selected = !list_owner && cpu_address[31:8] == 24'hf005e1;
	wire bank = cpu_address[7];
	wire [4:0] regno = cpu_address[6:2];
	wire known = regno <= 3 || regno == 9 || regno == 10 || (regno >= 12 && regno <= 16);
	wire malformed = !known || cpu_address[1:0] != 0 || cpu_lanes == 0 || cpu_command == 3;
	wire access_ok = selected && !malformed && cpu_lanes == 15;
	wire narrow = selected && cpu_command != 0 && !malformed && cpu_lanes != 15;
	wire [31:0] mask = {{8{cpu_lanes[3]}},{8{cpu_lanes[2]}},{8{cpu_lanes[1]}},{8{cpu_lanes[0]}}};
	assign refusal = narrow ? 3'd2 : status[bank];
	assign cpu_ready = advance && !reset && !list_owner && (selected ? cpu_command != 0 : ready);
	assign cpu_error = !list_owner && (selected ? cpu_command != 0 && malformed : bus_fault);
	assign cpu_rdata = !selected ? rdata : cpu_command != 1 || malformed ? 0 : narrow ? mask : reply[bank];

	logic owner, turn;
	logic [1:0] age;
	logic [1:0] grant_command;
	logic [31:0] grant_address, grant_data;
	wire pick = cmd[turn] != 0 ? turn : !turn;
	wire stalled = list_owner && !ready;
	assign cpu_hold = stalled;
	assign prefetch_hold = stalled;
	assign event_irq = |events;
	genvar i;
	generate for (i=0;i<2;i++) begin : lists
		cons32_compact_seq sequencer (.burst(),.clk,.reset,.advance,
			.complete(list_owner && owner == i && ready),.bus_fault,.event_irq(events[i]),
			.reg_read(access_ok && bank == i && cpu_command == 1),
			.reg_write(access_ok && bank == i && cpu_command == 2),.regno,
			.reg_data(cpu_data),.data_in(rdata),.command(cmd[i]),.address(addr[i]),
			.write_data(payload[i]),.readback(reply[i]),.refusal(status[i]));
	end endgenerate
	always_ff @(posedge clk) begin
		if (reset) begin
			list_owner <= 0;
			owner <= 0;
			turn <= 0;
			age <= 0;
		end else if (advance) begin
			if (list_owner) begin
				if (ready) begin
					list_owner <= 0;
					turn <= !owner;
				end
			end else if (!terminal_edge && !cpu_busy_next && cpu_command == 0 && cmd[pick] != 0) begin
				// Freeze the entire request before it reaches the shared decoder.
				grant_command <= cmd[pick];
				grant_address <= addr[pick];
				grant_data <= payload[pick];
				list_owner <= 1;
				owner <= pick;
			end
			age <= stalled ? (age == 3 ? age : age + 1'b1) : 2'd0;
		end
	end
	assign command = list_owner ? grant_command : selected ? 2'd0 : cpu_command;
	assign address = list_owner ? grant_address : cpu_address;
	assign wdata = list_owner ? grant_data : cpu_data;
	assign waited = list_owner ? age : cpu_waited;
	assign lanes = list_owner ? 4'hf : cpu_lanes;
endmodule
