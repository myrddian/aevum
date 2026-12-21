// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module emu (
	`include "sys/emu_ports.vh"
);
	wire mem_clk, video_clk, cpu_clk, locked, initialized, loaded;
	wire [2:0] phase;
	wire [1:0] buttons;
	wire [127:0] status;
	wire [15:0] index, file_data;
	wire [26:0] file_address;
	wire downloading, wr, file_wait;
	// Main_MiSTer sends boot0.rom and boot1.rom from the core folder at start, as menu 0 with
	// extension 0 and 1 (ADR 0074): the native loader, then the microcode, which starts the CPU.
	localparam [15:0] BOOT_LOADER = 16'h00, BOOT_MICROCODE = 16'h40;

	altera_pll #(.reference_clock_frequency("50.0 MHz"), .number_of_clocks(2),
		.operation_mode("direct"), .output_clock_frequency0("128.0 MHz"), .output_clock_frequency1("25.6 MHz")) mem_pll (
		.refclk(CLK_50M), .rst(1'b0), .outclk({video_clk,mem_clk}), .locked(locked), .fbclk(1'b0));
	// The memory divider also needs a cold reset before the first guest clock exists.
	logic [2:0] cold_pipe = '1;
	always_ff @(posedge mem_clk or negedge locked)
		if (!locked) cold_pipe <= '1;
		else cold_pipe <= {cold_pipe[1:0], 1'b0};
	logic [1:0] warm_pipe = '1;
	always_ff @(posedge cpu_clk) warm_pipe <= {warm_pipe[0], RESET};
	wire [10:0] key;
	wire [24:0] mouse;
	wire key_valid, mouse_valid, ro, buffer_wr;
	wire [9:0] sd_rd, sd_wr, ack, mount;
	wire [31:0] key_word, mouse_word, pad_word;
	wire pad_valid;
	wire [31:0] joy[4];
	wire [15:0] joy_buttons[4], stick_l[4], stick_r[4], triggers[4];
	genvar port;
	generate for (port=0; port<4; port=port+1) begin : ports
		assign joy_buttons[port] = joy[port][15:0];
	end endgenerate
	// Ten disk slots share one request LBA and one sector buffer. Only the requested disk acts.
	wire [31:0] sd_lba[10], disk_lba;
	wire [15:0] buffer_q[10], disk_q;
	wire [5:0] block_count[10];
	wire [12:0] buffer_addr;
	wire [15:0] buffer_data;
	wire [63:0] image_bytes;
	genvar disk;
	generate for (disk=0; disk<10; disk=disk+1) begin : disks
		assign {sd_lba[disk],buffer_q[disk],block_count[disk]} = {disk_lba,disk_q,6'd0};
	end endgenerate
	wire input_reset = !initialized || !loaded || warm_pipe[1] || status[0] || buttons[1];
	cons32_keyboard keyboard (.clk(cpu_clk), .reset(input_reset), .key, .valid(key_valid), .word(key_word));
	cons32_mouse pointer (.clk(cpu_clk), .reset(input_reset), .accept(!key_valid),
		.packet(mouse), .valid(mouse_valid), .word(mouse_word));
	cons32_gamepads gamepads (.clk(cpu_clk), .reset(input_reset), .accept(!key_valid && !mouse_valid),
		.buttons(joy_buttons), .left_stick(stick_l), .right_stick(stick_r), .triggers, .valid(pad_valid), .word(pad_word));
	localparam CONFIG = {"CONS32;;F1,UCO,Load microcode;F2,C3N,Load native image;F3,ROM,Load ROM;",
	                     "S0,IMGVHD,Boot disk;SC1,IMGVHD,System disk;SC2,IMGVHD,User disk;",
	                     "SC3,IMGVHD,Disk 3;SC4,IMGVHD,Disk 4;SC5,IMGVHD,Disk 5;SC6,IMGVHD,Disk 6;",
	                     "SC7,IMGVHD,Disk 7;SC8,IMGVHD,Disk 8;SC9,IMGVHD,Disk 9;",
	                     "R[0],Warm reset;J1,A,B,X,Y,L,R,Select,Start,L3,R3,Guide;"};
	hps_io #(.CONF_STR(CONFIG), .WIDE(1), .VDNUM(10)) host (
		.joystick_0(joy[0]), .joystick_l_analog_0(stick_l[0]), .joystick_r_analog_0(stick_r[0]),
		.joystick_lt_analog_0(triggers[0][7:0]), .joystick_rt_analog_0(triggers[0][15:8]),
		.joystick_1(joy[1]), .joystick_l_analog_1(stick_l[1]), .joystick_r_analog_1(stick_r[1]),
		.joystick_lt_analog_1(triggers[1][7:0]), .joystick_rt_analog_1(triggers[1][15:8]),
		.joystick_2(joy[2]), .joystick_l_analog_2(stick_l[2]), .joystick_r_analog_2(stick_r[2]),
		.joystick_lt_analog_2(triggers[2][7:0]), .joystick_rt_analog_2(triggers[2][15:8]),
		.joystick_3(joy[3]), .joystick_l_analog_3(stick_l[3]), .joystick_r_analog_3(stick_r[3]),
		.joystick_lt_analog_3(triggers[3][7:0]), .joystick_rt_analog_3(triggers[3][15:8]),
		.ps2_key(key), .ps2_mouse(mouse), .sd_lba, .sd_rd, .sd_wr, .sd_ack(ack), .sd_blk_cnt(block_count),
		.sd_buff_addr(buffer_addr), .sd_buff_dout(buffer_data), .sd_buff_din(buffer_q), .sd_buff_wr(buffer_wr),
		.img_mounted(mount), .img_readonly(ro), .img_size(image_bytes),
		.clk_sys(cpu_clk), .HPS_BUS, .buttons, .status, .ioctl_index(index), .ioctl_wr(wr),
		.ioctl_download(downloading), .ioctl_addr(file_address), .ioctl_dout(file_data), .ioctl_wait(file_wait));
`ifdef CONS32_CLOCK_WAIT
	localparam bit CLOCK_WAIT = 1;
`else
	localparam bit CLOCK_WAIT = 0;
`endif
	cons32_machine #(.WITH_WAIT(CLOCK_WAIT)) machine (.clk_mem(mem_clk), .cold(cold_pipe[2]),
		.warm(warm_pipe[1] || status[0] || buttons[1]),
		.download(downloading && (index == 1 || index == BOOT_MICROCODE)),
		.native_dl(downloading && (index == 2 || index == BOOT_LOADER)), .rom_dl(downloading && index == 3), .file_wait,
		.input_push(key_valid || mouse_valid || pad_valid),
		.event_word(key_valid ? key_word : mouse_valid ? mouse_word : pad_word),
		.mount, .readonly_image(ro), .image_bytes, .sd_lba(disk_lba), .sd_rd, .sd_wr, .ack,
		.buffer_addr(buffer_addr[7:0]), .buffer_data, .buffer_q(disk_q), .buffer_wr,
		.wr, .file_address, .file_data, .cpu_clk, .initialized, .loaded, .phase, .audio_left(AUDIO_L), .audio_right(AUDIO_R),
		.SDRAM_CLK, .SDRAM_nRAS, .SDRAM_nCAS, .SDRAM_nWE, .SDRAM_nCS, .SDRAM_A, .SDRAM_BA, .SDRAM_DQ);

	// A blank 640x480 raster keeps the MiSTer OSD available before a guest is loaded.
	logic [9:0] x = 0, y = 0;
	always_ff @(posedge video_clk) begin
		if (x == 799) begin
			x <= 0;
			y <= y == 524 ? 0 : y + 1'b1;
		end else x <= x + 1'b1;
	end
	assign CLK_VIDEO = video_clk;
	assign CE_PIXEL = 1'b1;
	assign VGA_HS = x >= 656 && x < 752;
	assign VGA_VS = y >= 490 && y < 492;
	assign VGA_DE = x < 640 && y < 480;
	assign VIDEO_ARX = 4;
	assign VIDEO_ARY = 3;
	assign {VGA_R,VGA_G,VGA_B,VGA_SL,VGA_F1,VGA_SCALER,VGA_DISABLE} = '0;
	assign {HDMI_FREEZE,HDMI_BLACKOUT,HDMI_BOB_DEINT} = '0;
	assign LED_USER = initialized && loaded && phase == 3;
	assign {BUTTONS,LED_POWER} = '0;
	assign LED_DISK = |{sd_rd,sd_wr,ack};
	assign AUDIO_S = 1'b1;
	assign AUDIO_MIX = 2'b00;
	assign {DDRAM_CLK,DDRAM_BURSTCNT,DDRAM_ADDR,DDRAM_DIN,DDRAM_BE,DDRAM_RD,DDRAM_WE} = '0;
	assign {SDRAM_CKE,SDRAM_DQML,SDRAM_DQMH} = 'z;
	assign {SD_SCK,SD_MOSI,SD_CS,ADC_BUS} = 'z;
	assign {UART_RTS,UART_TXD,UART_DTR} = '0;
	assign USER_OUT = '1;
endmodule
