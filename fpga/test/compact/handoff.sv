// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Replay guest files at the MiSTer WIDE boundary. RAM and CPU are monitors.
module handoff;
	bit clk, clk_mem, reset=1, native_dl, micro_dl, wr;
	always #4 clk=!clk;
	bit [26:0] file_address;
	bit [15:0] file_data;
	wire stall, hold_cpu, request, loaded, cw, dw;
	wire [31:0] address, data;
	wire [3:0] lanes;
	wire [11:0] index;
	wire [63:0] word_data;
	int cycles, count, controls, dispatches;
	wire ready=cycles%11!=3;
	cons32_native_loader #(.IMAGE_VERSION(7)) loader(.clk,.cold(reset),.initialized(1'b1),.download(native_dl),
		.wr,.ready,.file_address,.file_data,.stall,.hold_cpu,.request,.address,.data,.lanes);
	cons32_download #(.IMAGE_VERSION(4)) micro(.clk,.reset,.download(micro_dl),.wr,.accepted(1'b1),
		.address(file_address),.data(file_data),.loaded,.control_we(cw),.dispatch_we(dw),
		.program_addr(index),.program_data(word_data));
	bit buffer_wr, selected;
	bit [9:0] mount, ack;
	bit [9:0] offset;
	bit [31:0] value;
	bit [1:0] cmd;
	bit [7:0] buffer_addr;
	bit [15:0] buffer_data;
	wire [31:0] sd_lba,q;
	wire [9:0] sd_rd,sd_wr;
	wire read_failed,read_done;
	wire [2:0] refusal;
	cons32_disk disk(.clk,.clk_mem,.reset,.advance(1'b1),.selected,.list_start(1'b0),
		.list_target(0),.idle(),.read_done,.read_failed,.cmd,.offset,.lanes(4'hf),
		.data(value),.q,.refusal,.irq_event(),.mount,.readonly_image(1'b1),.image_bytes(64'd33554432),
		.sd_lba,.sd_rd,.sd_wr,.ack,.buffer_wr,.buffer_addr,.buffer_data,.buffer_q());
	reg [7:0] kernel[0:524287], ucode[0:34823], sector[0:511];
	int fd, length;
	string kfile,ufile,dfile;
	always @(posedge clk) begin
		cycles<=cycles+1;
		if(cycles>6000000 || read_failed || sd_wr) $fatal(1,"timeout or unexpected disk state");
		if(request && ready) begin
			for(int b=0;b<4;b++) if(lanes[b]) begin
				assert(address+b==count);
				if(count<length-8) assert(data[b*8+:8]==kernel[count+8]);
				if(count>=length-8) assert(data[b*8+:8]==0);
				count++;
			end
		end
		if(cw) begin
			assert(index==controls);
			for(int b=0;b<8;b++) assert(word_data[b*8+:8]==ucode[8+8*controls+b]);
			controls++;
		end
		if(dw) begin
			assert(index==dispatches);
			for(int b=0;b<2;b++) assert(word_data[b*8+:8]==ucode[32776+2*dispatches+b]);
			dispatches++;
		end
	end
	// Present valid payloads under incompatible headers. Both loaders
	// must reject the files before writing the first word, then allow retry.
	task automatic reject_legacy;
		native_dl=1;
		wr=1;
		for (int i=0;i<16;i+=2) begin
			file_address=i;
			file_data=i==4 ? 6 : {kernel[i+1],kernel[i]};
			@(negedge clk);
			assert(!request);
		end
		native_dl=0;
		wr=0;
		@(negedge clk);
		assert(hold_cpu && count==0);
		micro_dl=1;
		wr=1;
		for (int i=0;i<34824;i+=2) begin
			file_address=i;
			file_data=i==4 ? 3 : {ucode[i+1],ucode[i]};
			@(negedge clk);
		end
		micro_dl=0;
		wr=0;
		@(negedge clk);
		assert(!loaded && controls==0 && dispatches==0);
		$display("PASS legacy C32N v6 and C32U v3 rejected before first write");
	endtask
	task automatic check_lba(input int lba);
		if($fseek(fd,lba*512,0)!=0 || $fread(sector,fd)!=512) $fatal(1,"short sector");
		selected=1; cmd=2; offset=512; value=lba;
		@(negedge clk);
		offset=520; value=1;
		@(negedge clk);
		selected=0; cmd=0;
		while(!sd_rd) @(negedge clk);
		assert(sd_lba==lba);
		repeat(9) @(negedge clk);
		ack=1; buffer_wr=1;
		for(int i=0;i<256;i++) begin
			buffer_addr=i;
			buffer_data={sector[2*i+1],sector[2*i]};
			@(negedge clk);
		end
		ack=0; buffer_wr=0;
		while(!read_done) @(negedge clk);
		@(negedge clk);
		selected=1; cmd=1; offset=516;
		#1; assert(q==2 && refusal==0);
		for(int i=0;i<128;i++) begin
			offset=i*4;
			#1; clk_mem=1;
			#1; clk_mem=0;
			assert(!refusal);
			for(int b=0;b<4;b++) assert(q[b*8+:8]==sector[4*i+b]);
			@(negedge clk);
		end
		selected=0; cmd=0;
		$display("PASS LBA %0d read and compared 512 bytes",lba);
	endtask
	initial begin
		if(!$value$plusargs("kernel=%s",kfile) || !$value$plusargs("micro=%s",ufile)
		  || !$value$plusargs("disk=%s",dfile)) $fatal(1,"missing files");
		fd=$fopen(kfile,"rb");
		if(!fd) $fatal(1,"missing kernel");
		length=$fread(kernel,fd);
		assert(length>8 && length<524288 && length%2==0);
		$fclose(fd);
		fd=$fopen(ufile,"rb");
		if(!fd || $fread(ucode,fd)!=34824) $fatal(1,"bad microcode");
		$fclose(fd);
		fd=$fopen(dfile,"rb");
		if(!fd) $fatal(1,"missing disk");
		repeat(3) @(negedge clk);
		reset=0; mount=1;
		@(negedge clk);
		mount=0;
		reject_legacy();
		native_dl=1;
		@(negedge clk);
		for(int i=0;i<length;i+=2) begin
			while(stall) @(negedge clk);
			wr=1; file_address=i; file_data={kernel[i+1],kernel[i]};
			@(negedge clk);
			wr=0;
		end
		native_dl=0;
		while(hold_cpu) @(negedge clk);
		assert(count==16777216 && !loaded);
		$display("PASS C32N payload %0d bytes, zero-filled %0d bytes",length-8,count-length+8);
		micro_dl=1; wr=1;
		for(int i=0;i<34824;i+=2) begin
			file_address=i; file_data={ucode[i+1],ucode[i]};
			@(negedge clk);
		end
		micro_dl=0; wr=0;
		@(negedge clk);
		assert(loaded && controls==4096 && dispatches==1024);
		$display("PASS C32U loaded, 4096 control words and 1024 dispatch entries");
		check_lba(0); check_lba(1); check_lba(65535);
		$fclose(fd);
		$finish;
	end
endmodule
