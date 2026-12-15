// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

	wire hs,vs,de;
	wire [23:0] rgb;
	bit video_clk;
	always #19.53125 video_clk=!video_clk;
	localparam logic [23:0] colours[0:7]='{24'hffffff,24'hffff00,24'h00ffff,24'h00ff00,
		24'hff00ff,24'hff0000,24'h0000ff,24'h000000};
	int words, lines;
	always @(posedge gfx_clk) begin
		if (ddram_fwd.DDRAM_RD) begin
			assert(ddram_fwd.DDRAM_BURSTCNT==16 && ddram_fwd.DDRAM_ADDR[28:21]==8'h30);
			lines++;
		end
		if (ddram_fwd.DDRAM_WE && ddram_fwd.DDRAM_ADDR[28:19]==10'h0c5) begin
			if (ddram_fwd.DDRAM_ADDR[18:0]!=words || ddram_fwd.DDRAM_BE!=255)
				$fatal(1,"address or byte enable at %d: %h",words,ddram_fwd.DDRAM_ADDR);
			if (ddram_fwd.DDRAM_DIN!={2{8'd0,colours[words/19200]}})
				$fatal(1,"bad colour at word %d: %h",words,ddram_fwd.DDRAM_DIN);
			words++;
		end
	end
	always @(posedge cpu_clk) if (!machine.reset) begin
		if(phase==4 || (machine.gfx_sel && machine.ready && (machine.error || machine.reason!=0)))
			$fatal(1,"guest error %x",machine.address);
	end
	initial begin
		int fd;
		scaler_rev='0;
		fd=$fopen("bars.uco","rb");
		if(!fd || $fread(bytes,fd)!=34824) $fatal(1,"missing bars");
		$fclose(fd);
		repeat(3) @(posedge cpu_clk);
		@(negedge clk_mem);
		cold=0;
		wait(initialized);
		@(negedge cpu_clk);
		upload(34824);
		assert(loaded);
		wait(machine.video.graphics.scan_fwd.done);
		scaler_rev.FB_VBL=1;
		repeat(12) @(negedge cpu_clk);
		assert(lines==2400);
		assert(words==153600 && scaler_fwd.FB_BASE==32'h31400000);
		assert(scaler_fwd.FB_EN && !scaler_fwd.FB_FORCE_BLANK && scaler_fwd.FB_WIDTH==640 && scaler_fwd.FB_HEIGHT==480);
		$display("PASS V2 colour bands, all 307200 pixels and MiSTer framebuffer selection");
		$finish;
	end
	initial #65000000 $fatal(1,"timeout pixels=%d",words*2);
