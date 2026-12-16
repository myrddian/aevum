// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Hold ENDB for long enough to expose every second-band dependency.
module band_hazard_test;
	bit clk, reset=1, launch;
	always #5 clk=!clk;
	logic [31:0] words [0:5119], q;
	wire [12:0] address;
	wire group_valid, row_valid, blit_valid, done, row_managed;
	wire [3:0] reason, group_mask;
	wire [13:0] group_word;
	wire [23:0] row_addr;
	bit group_done, row_done;
	int groups, rows, beats, delay;
	bit early_group, early_row;
	cp_walk walk (
		.clk,.reset,.launch,.job(1'b0),.metadata(1'b0),.front(1'b0),.address,.q,
		.events(),.done,.failed(),.reason,.index(),
		.cfg_valid(),.cfg_addr(),.cfg_data(),.cfg_ready(1'b1),
		.group_valid,.group_word,.group_mask,.group_x(),.group_y(),.last_pc(),
		.group_done,.group_ready(1'b1),.group_error(1'b0),
		.row_valid,.row_managed,.row_addr,.row_data(32'd0),.row_done,
		.row_ready(1'b1),.row_error(1'b0),.blit_valid,.blit_data(),
		.blit_ready(1'b1),.blit_done(delay==1),.blit_error(1'b0)
	);

	always @(posedge clk) begin
		q<=words[address];
		group_done<=group_valid;
		row_done<=row_valid;
		if(launch) begin
			groups=0;
			rows=0;
			beats=0;
			early_group=0;
			early_row=0;
		end
		if(delay) delay<=delay-1;
		if(blit_valid) begin
			assert(delay==0);
			beats++;
			if(beats%6==0) delay<=250;
		end
		if(group_valid) begin
			assert(group_word==groups*8192 && group_mask==15);
			if(delay) early_group=1;
			groups++;
		end
		if(row_valid) begin
			assert(row_managed && row_addr==words[1072]+rows*4);
			if(delay) early_row=1;
			rows++;
		end
	end

	task automatic set_surface(input int slot, base, pitch, flags);
		int at_word;
		at_word=1024+16*slot;
		words[at_word]=base;
		words[at_word+1]='h20004;
		words[at_word+2]=pitch;
		words[at_word+3]=flags;
	endtask

	task automatic run(input int target, pitch, tex, tab, input bit allow_row, allow_group);
		set_surface(1,target,pitch,'h80000003);
		set_surface(2,tex,4,'h80000213);
		set_surface(3,tab,4,'h80000213);
		launch=1;
		@(negedge clk);
		launch=0;
		wait(done);
		@(negedge clk);
		assert(!reason && groups==2 && rows==2 && beats==12 && delay==0);
		assert(early_row==allow_row && early_group==allow_group)
			else $fatal(1,"target %h stride %d tex %h table %h early %b/%b",
				target,pitch,tex,tab,early_row,early_group);
	endtask

	initial begin
		words[0]='h10000200; // texture
		words[1]='h10000301; // row table
		words[2]='h14010101;
		words[3]=0;
		words[4]='h11000020;
		words[5]='h22010001;
		words[6]=1;
		words[7]='h20020000;
		words[9]='h20004;
		words[10]='h23000000;
		words[1536]='h10000000;
		words[1537]=23<<26;
		repeat(3) @(negedge clk);
		reset=0;
		run(0,4,'h800000,'h801000,1,1);
		run(0,4,0,'h801000,1,0);
		run(0,4,'h800000,0,0,0);
		run('h800000,4,'h800000,'h800000,0,0);
		run('h400000,4,'h800000,'h801000,0,0);
		run(0,4096,'h800000,'h801000,0,0);
		run('h3fffff,4095,'h800000,'h801000,1,1);
		$display("PASS ENDB texture and row interlocks at both address and stride boundaries");
		$finish;
	end
	initial #150000 $fatal(1,"band hazard timeout");
endmodule
