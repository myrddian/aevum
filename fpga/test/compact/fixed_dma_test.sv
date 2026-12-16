// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module fixed_dma_test;
	bit clk, reset, advance=1, complete, bus_fault, reg_read, reg_write;
	bit [4:0] regno;
	bit [31:0] reg_data, data_in;
	wire event_irq;
	wire [1:0] command;
	wire [31:0] address, write_data, readback;
	wire [2:0] refusal;
	cons32_compact_seq dut (.*);
	always #5 clk = !clk;

	task automatic put(input bit [4:0] index, input int value);
		regno = index;
		reg_data = value;
		reg_write = 1;
		@(posedge clk);
		assert(refusal == 0);
		@(negedge clk);
		reg_write = 0;
	endtask

	task automatic beat(input bit [1:0] op, input int addr, value);
		data_in = value;
		repeat ($urandom_range(1,6)) begin
			@(posedge clk);
			assert(command == op && address == addr);
			if (op == 2) assert(write_data == value);
			@(negedge clk);
		end
		complete = 1;
		@(negedge clk);
		complete = 0;
	endtask

	task automatic begin_copy(input int flags);
		put(9,1);
		beat(1,'h1000,'h30000000);
		beat(1,'h1004,flags);
		beat(1,'h2000,'h4000);
		beat(1,'h2004,'hf005c38c);
		beat(1,'h2008,16);
		beat(1,'h200c,3);
	endtask

	initial begin
		reset = 1;
		@(negedge clk);
		reset = 0;
		put(0,'h1000);
		put(1,2);
		put(2,'h2000);
		put(3,1);
		begin_copy('h100);
		beat(1,'hf005c38c,123);
		put(9,2);
		assert(command == 0);
		for (int mode=3;mode>=0;mode--) begin
			begin_copy(mode << 8);
			for (int i=0;i<16;i++) begin
				beat(1,'hf005c38c+(mode[0] ? 0 : 4*i),100+i);
				beat(2,'h4000+(mode[1] ? 0 : 4*i),100+i);
			end
			beat(1,'h1008,0);
			beat(1,'h100c,0);
			regno = 10;
			@(posedge clk);
			assert(readback == 9 && command == 0);
			@(negedge clk);
		end
		$display("PASS compact fixed DMA stalls, direction and cancellation");
		$finish;
	end
endmodule
