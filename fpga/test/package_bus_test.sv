// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module package_bus_test;
	bit clk, reset = 1, ready, drive_addr, drive_data;
	bit [2:0] host = 1;
	bit [31:0] addr_out, data_out;
	tri [31:0] address, data;
	wire [1:0] command;
	wire [3:0] lanes;
	wire accepted, stopped;
	assign address = drive_addr ? addr_out : 32'bz;
	assign data = drive_data ? data_out : 32'bz;
	cons32_processor dut (
		.clk, .reset, .irq(1'b0), .bus_ready(ready), .deny_own(1'b0), .deny_prefetch(1'b0),
		.bus_reply(4'd0), .host_command(host), .address, .data, .bus_command(command), .bus_lanes(lanes),
		.program_accepted(accepted), .stopped
	);

	task automatic tick;
		#2 clk = 1;
		#2 clk = 0;
		#2;
	endtask

	task automatic host_edge(input bit [2:0] op, input int addr, input int value, input bit expect_ack);
		host = op;
		drive_addr = 1;
		drive_data = 1;
		addr_out = addr;
		data_out = value;
		#1;
		if (command !== 0 || accepted !== expect_ack) $fatal(1, "host command %0d at %h", op, addr);
		tick();
	endtask

	task automatic control_word(input int addr, input bit [63:0] word);
		host_edge(2, addr, word[31:0], 0);
		host_edge(3, addr, word[63:32], 1);
	endtask

	task automatic resume_bus;
		drive_addr = 0;
		drive_data = 0;
		host = 0;
		#1;
	endtask

	task automatic await_command(input bit [1:0] expected);
		for (int n = 0; n < 12 && command !== expected; n++) tick();
		if (command !== expected || address !== 4 || lanes !== 4'hf) $fatal(1, "missing transfer %d", expected);
	endtask

	initial begin
		tick();
		if (address !== 32'bz || data !== 32'bz) $fatal(1, "held CPU drives bus");
		host_edge(3, 1, 0, 0);
		host_edge(2, 1, 0, 0);
		host_edge(3, 2, 0, 0);
		host_edge(4, 1024, 0, 0);
		control_word(0, (64'd1 << 41) | (64'd18 << 26) | (64'd1 << 24)); // A0 = 4
		control_word(1, (64'd17 << 26) | (64'd2 << 11));                 // [A0] = 1
		control_word(2, (64'd2 << 24) | (64'd1 << 11));                  // M0 = [A0]
		control_word(3, 64'd2 << 11);                                   // [A0] = M0
		reset = 0;
		resume_bus();
		await_command(2);
		if (data !== 1) $fatal(1, "CPU write data");
		host_edge(5, 4, 4, 0);
		resume_bus();
		if (command !== 2 || address !== 4 || data !== 1) $fatal(1, "pending write lost");
		ready = 1;
		tick();
		await_command(1);
		if (data !== 32'bz) $fatal(1, "CPU drives data on read");
		drive_data = 1;
		data_out = 32'h5a83c617;
		tick();
		drive_data = 0;
		await_command(2);
		if (data !== data_out) $fatal(1, "read data failed to reach the next write");
		tick();
		tick();
		if (!stopped || address !== 32'bz || data !== 32'bz) $fatal(1, "stopped CPU drives bus");
		$display("Shared pads: programming, snoop, wait, read, write and high impedance passed");
		$finish;
	end
endmodule
