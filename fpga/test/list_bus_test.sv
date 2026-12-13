// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module list_bus_test;
	typedef struct packed {
		logic [1:0] command;
		logic [31:0] address, data;
		logic [3:0] lanes;
		logic [31:0] waited;
	} bus_t;
	bus_t before_cpu, after_cpu, cpu, expected, pins;
	bit clk, reset, advance, terminal_edge, ready, lock_wait, discard_after_tick;
	logic [3:0] timed, critical, urgent, normal;
	wire deny_own, deny_prefetch, grant, list_owner, cpu_ready, list_complete;
	wire [1:0] selected, owner_channel;
	logic [31:0] tick;
	wire [31:0] list_address = 32'hf0000000 + (tick << 4) + {28'd0, selected, 2'b0};
	wire list_write = tick[0] ^ selected[0];
	wire [31:0] list_data = list_write ? ~list_address : 0;
	cons32_list_bus dut (
		.clk, .reset, .advance, .terminal_edge, .ready, .lock_wait, .discard_after_tick,
		.cpu_busy_next(after_cpu.command != 0), .cpu_command(cpu.command), .cpu_address(cpu.address),
		.cpu_data(cpu.data), .cpu_lanes(cpu.lanes), .cpu_waited(cpu.waited),
		.timed, .critical, .urgent, .normal, .selected, .grant, .deny_own, .deny_prefetch,
		.list_write, .list_address, .list_data, .list_owner, .owner_channel, .cpu_ready, .list_complete,
		.command(pins.command), .address(pins.address), .wdata(pins.data), .lanes(pins.lanes), .waited(pins.waited)
	);
	integer vectors, count = 0;
	logic [1:0] gates, choice, owner;
	logic issue, completed, occupied;

	task automatic read_bus(output bus_t bus);
		if ($fscanf(vectors, "%h %h %h %h %h", bus.command, bus.address, bus.data, bus.lanes, bus.waited) != 5)
			$fatal(1, "truncated bus at edge %0d", tick);
	endtask

	task automatic compare_edge;
		cpu = before_cpu;
		#1;
		if (grant !== issue || (issue && selected !== choice) || list_complete !== completed)
			$fatal(1, "edge %0d grant/channel/complete RTL %b/%d/%b C %b/%d/%b",
			       tick, grant, selected, list_complete, issue, choice, completed);
		if (advance && {deny_prefetch,deny_own} !== gates)
			$fatal(1, "edge %0d CPU gates RTL %b%b C %b", tick, deny_prefetch, deny_own, gates);
		if (cpu_ready !== (advance && !list_owner && ready))
			$fatal(1, "edge %0d CPU response routed to wrong owner", tick);
		clk = 1;
		#1;
		cpu = after_cpu;
		#1;
		if (pins !== expected || list_owner !== occupied || (occupied && owner_channel !== owner))
			$fatal(1, "edge %0d physical bus RTL %h owner %b/%d C %h owner %b/%d",
			       tick, pins, list_owner, owner_channel, expected, occupied, owner);
		clk = 0;
		#1;
	endtask

	initial begin
		string path;
		reset = 1;
		#1 clk = 1;
		#1 clk = 0;
		reset = 0;
		if (!$value$plusargs("vectors=%s", path)) $fatal(1, "missing vectors");
		vectors = $fopen(path, "r");
		if (!vectors) $fatal(1, "cannot open vectors");
		while ($fscanf(vectors, "%h", tick) == 1) begin
			if ($fscanf(vectors, "%h %h %h %h %h %h %h %h %h",
			    advance, terminal_edge, ready, lock_wait, discard_after_tick, timed, critical, urgent, normal) != 9)
				$fatal(1, "truncated inputs");
			read_bus(before_cpu);
			read_bus(after_cpu);
			if ($fscanf(vectors, "%h %h %h %h %h %h", gates, issue, choice, completed, occupied, owner) != 6)
				$fatal(1, "truncated expectations");
			read_bus(expected);
			compare_edge();
			count++;
		end
		if (count != 33024) $fatal(1, "expected 33024 edges, got %0d", count);
		$display("Four-channel list bus: %0d C arbitration edges matched", count);
		$finish;
	end
endmodule
