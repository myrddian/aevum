// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module list_bus_machine_test;
	bit clk, reset;
	logic [3:0] normal, timed;
	logic [1:0] req_cmd[4];
	logic [31:0] req_addr[4], req_data[4], port[8];
	wire [1:0] cpu_command, command, selected, owner_channel, event_code;
	wire [3:0] cpu_lanes, lanes;
	wire [31:0] cpu_address, cpu_data, cpu_waited, address, wdata, waited;
	wire [2:0] phase;
	wire deny_own, deny_prefetch, cpu_ready, list_owner;
	cons32_cpu #(.ARBITRATED_BUS(1)) cpu (
		.clk, .reset, .host_hold(1'b0), .control_we(1'b0), .dispatch_we(1'b0),
		.program_addr(12'd0), .program_data(64'd0), .program_accepted(), .irq(1'b0),
		.bus_ready(cpu_ready), .bus_error(!list_owner && port[7][1]), .bus_refused(1'b0), .refusal_reason(8'd0),
		.deny_own, .deny_prefetch, .bus_rdata(port[6]), .external_write(1'b0),
		.external_store(1'b0), .external_data(32'd0), .next_edge(), .next_busy(), .stopping(),
		.external_addr(32'd0), .external_length(32'd0), .bus_command(cpu_command), .bus_addr(cpu_address),
		.bus_wdata(cpu_data), .bus_waited(cpu_waited), .bus_lanes(cpu_lanes), .phase, .event_code
	);
	cons32_list_bus arbiter (
		.clk, .reset, .advance(!cpu.stopped), .terminal_edge(cpu.halt || cpu.fatal),
		.cpu_command, .cpu_address, .cpu_data, .cpu_lanes, .cpu_waited, .cpu_busy_next(cpu.busy_next),
		.ready(port[7][0]), .lock_wait({port[7],port[6]} == 64'h200000000), .discard_after_tick(1'b0),
		.timed, .critical(4'd0), .urgent(4'd0), .normal, .deny_own, .deny_prefetch, .grant(), .selected,
		.list_write(req_cmd[selected] == 2), .list_address(req_addr[selected]), .list_data(req_data[selected]),
		.list_owner, .owner_channel, .cpu_ready, .list_complete(), .command, .address, .wdata, .lanes, .waited
	);
	wire [31:0] source_id = list_owner ? 32'd2 + {30'd0,owner_channel} : {31'd0,(cpu_command != 0)};
	integer vectors, count = 0;
	logic [11:0] expected_pc;
	logic [2:0] expected_phase;
	logic [1:0] expected_event;

	task automatic check_edge;
		for (int i = 0; i < 4; i++) begin
			if ($fscanf(vectors, "%h %h %h", req_cmd[i], req_addr[i], req_data[i]) != 3)
				$fatal(1, "incomplete channel request");
		end
		for (int i = 0; i < 8; i++) begin
			if ($fscanf(vectors, "%h", port[i]) != 1) $fatal(1, "incomplete machine bus");
		end
		if ($fscanf(vectors, "%h %h %h", expected_pc, expected_phase, expected_event) != 3)
			$fatal(1, "incomplete CPU state");
		#1;
		if ({command,address,wdata,lanes,waited,source_id} !== {port[0][1:0],port[1],port[2],port[3][3:0],port[4],port[5]})
			$fatal(1, "edge %0d physical bus differs, source %0d/%0d addr %h/%h waited %0d/%0d",
			       count, source_id, port[5], address, port[1], waited, port[4]);
		clk = 1;
		#1;
		if ({cpu.pc,phase,event_code} !== {expected_pc,expected_phase,expected_event})
			$fatal(1, "edge %0d CPU pc %h/%h phase %d/%d event %d/%d",
			       count, cpu.pc, expected_pc, phase, expected_phase, event_code, expected_event);
		clk = 0;
		#1;
		count++;
	endtask

	initial begin
		string image, path;
		if (!$value$plusargs("image=%s", image) || !$value$plusargs("vectors=%s", path))
			$fatal(1, "missing C machine trace or microcode image");
		#1;
		$readmemh(image, cpu.control_store);
		reset = 1;
		#1 clk = 1;
		#1 clk = 0;
		reset = 0;
		cpu.a_regs[0] = 32'hf0000000;
		cpu.a_valid[0] = 1;
		cpu.m_regs[0] = 32'he13579bd;
		cpu.m_valid[0] = 1;
		vectors = $fopen(path, "r");
		if (!vectors) $fatal(1, "cannot open C machine trace");
		while ($fscanf(vectors, "%h %h", normal, timed) == 2) check_edge();
		if (phase !== 3 || cpu.clocks !== 64'(count)) $fatal(1, "C/RTL terminal edge mismatch");
		$display("CPU + list arbiter: C physical bus and CPU match through HALT on edge %0d", count);
		$finish;
	end
endmodule
