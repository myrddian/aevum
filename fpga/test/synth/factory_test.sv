// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Compare the serialized scan with eight build 51 oscillators. Writes
// coincident with a tick are delivered to the reference one edge later.
module factory_test;
	logic clk=0, reset=1, tick=0, accept=0, writing=0;
	logic [11:0] offset=0;
	logic [31:0] data=0;
	wire [31:0] shape_word = data;
	wire [31:0] q;
	wire [2:0] refusal;
	wire signed [21:0] left, right, send;
	cons32_synth dut(.*);
	always #5 clk = !clk;

	logic deferred;
	always_ff @(posedge clk) deferred <= accept && writing && tick;
	wire [7:0] rises, signs, routed;
	wire signed [15:0] waves [8];
	wire [7:0] levels [8], gains [8], pans [8];
	wire [31:0] refs [8];
	for (genvar v=0;v<8;v++) begin : original
		cons32_voice osc(.clk,.reset,.frame(tick),.data,
			.wr((deferred || (accept && writing && !tick)) && offset[8:6]==v),
			.regno(offset[5:2]),.prev_rise(rises[(v+7)%8]),.prev_sign(signs[(v+7)%8]),
			.rise(rises[v]),.phase_sign(signs[v]),.valid(),.readback(refs[v]),
			.amplitude(waves[v]),.envelope(levels[v]),.volume(gains[v]),
			.pan(pans[v]),.filtered(routed[v]));
	end

	int expected_l=0, expected_r=0, expected_s=0;
	int frames=0;
	task automatic capture;
		int a;
		if (32'(left)!=expected_l || 32'(right)!=expected_r || 32'(send)!=expected_s)
			$fatal(1,"frame %d (%d %d %d) expected (%d %d %d)",frames,
				left,right,send,expected_l,expected_r,expected_s);
		expected_l = 0;
		expected_r = 0;
		expected_s = 0;
		for (int v=0;v<8;v++) begin
			a = (32'(waves[v])*$signed({1'b0,levels[v]}))>>>8;
			a = (a*$signed({1'b0,gains[v]}))>>>8;
			if (routed[v]) expected_s += a;
			else begin
				expected_l += (a*(255-int'(pans[v])))>>>8;
				expected_r += (a*int'(pans[v]))>>>8;
			end
		end
		frames++;
	endtask

	task automatic access(input int v, n, value, input bit boundary);
		offset = 12'(1024+64*v+4*n);
		data = value;
		@(negedge clk);
		writing = 1;
		accept = 1;
		tick = boundary;
		#1;
		if (refusal!=0) $fatal(1,"factory write refused");
		if (boundary) capture();
		@(negedge clk);
		accept = 0;
		tick = 0;
		writing = 0;
		repeat (2) @(negedge clk);
	endtask

	// The factory path truncates after each gain. Check every step,
	// including negative products that would round differently at zero.
	always @(posedge clk) if (!reset && dut.step>=dut.ENV) begin
		int wide_product;
		wide_product = 32'(dut.fx_sample)*int'(dut.factor);
		assert(32'(dut.trunc_product)==(wide_product>>>8)) else $fatal(1,"factory scale");
	end

	task automatic fill;
		for (int v=0;v<8;v++) begin
			access(v,0,120103*(v+1),0);
			access(v,1,1234,0);
			access(v,2,(16<<(v%4))|7,0);
			access(v,3,0,0);
			access(v,4,208,0);
			access(v,5,v==0 ? 255 : v==7 ? 0 : 220-v*7,0);
			access(v,6,v*31,0);
			access(v,7,v%3==1 ? 1 : 0,0);
		end
	endtask

	initial begin
		repeat (5) @(negedge clk);
		reset = 0;
		fill();
		for (int f=0;f<512;f++) begin
			access(f%8,0,600003+f*101,1);
			// During the scan, toggling GATE twice must retrigger attack.
			if (f%19==0) begin
				access(3,2,128,0);
				access(3,3,16,0);
				access(3,2,135,0);
				access(3,3,0,0);
			end else begin
				for (int i=0;i<4;i++) access(i,1,1000+(f+i)%250,0);
			end
			for (int i=0;i<10;i++) access(i%8,6,(i+f)%256,0);
			// Original controls are already visible during the queued scan.
			for (int v=0;v<8;v++) begin
				offset = 12'(1024+64*v+24);
				@(negedge clk);
				#1;
				if (q!=refs[v]) $fatal(1,"control readback");
				@(negedge clk);
			end
			repeat (1372) @(negedge clk);
		end
		$display("PASS 512 factory ticks against eight build 51 voice instances");
		$finish;
	end
endmodule
