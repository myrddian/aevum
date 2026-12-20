// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Translate terminal results locally. Status stays nonzero for exactly one cycle.
module cons32_csc_reply (
	input wire clk, reset, complete, fault,
	input wire [2:0] reason,
	input wire [31:0] data,
	output logic [1:0] status,
	output logic [31:0] rdata
);
	always_ff @(posedge clk) begin
		status<=0;
		if (!reset && complete) begin
			status<=fault ? 3 : reason!=0 ? 2 : 1;
			rdata<=reason!=0 ? {29'd0,reason} : data;
		end
	end
endmodule

module cons32_csc_system (
	input wire clk_c, guest_reset, video_clk, push,
	input wire [31:0] event_word,
	output wire text_selected, hs,vs,de,
	output wire [23:0] rgb,
	input wire [15:0] mmio_addr,
	input wire [31:0] mmio_wdata,
	input wire [3:0] mmio_lanes,
	input wire mmio_write,
	input wire slot3_sel,
	output logic [31:0] slot3_rdata,
	output logic [1:0] slot3_status,
	// The machine timebase: 16 MHz edges while the guest runs, whatever the CPU is doing.
	output logic [63:0] edge_time,
	input wire sys_aux_advance,
	input wire [5:0] sys_aux_events,
	output logic sys_aux_irq
);
	wire [15:0] offset={mmio_addr[13:0],2'b0};
	wire keyboard=offset[15:12]==1;
	wire timers=offset[15:12]==2;
	wire console=offset[15:12]==6;
	wire text=offset[15:12]==7 || offset[15:12]==8;
	wire interrupt=offset[15:12]==10;
	wire [1:0] regno=offset[3:2];
	wire [10:0] index=mmio_addr[10:0]-11'h400;
	logic timer_phase,timer_wait;
	wire step=sys_aux_advance && timer_phase;
	wire hit=(slot3_sel || timer_wait) && (!timers || step);
	wire put=hit && mmio_write;
	wire [31:0] text_q,front,dropped,period[2],remaining[2];
	wire [5:0] count;
	wire [1:0] expiry,pending;
	wire [10:0] flags;
	wire refused,level;
	logic [1:0] mode;
	logic [15:0] cursor,style;
	wire [5:0] e=sys_aux_events;
	wire [10:0] sources={e[5:3],1'b0,e[2:1],1'b0,e[0],level,expiry};
	assign text_selected=mode!=0;
	always_ff @(posedge clk_c) begin
		if (guest_reset) begin
			timer_phase<=0;
			timer_wait<=0;
			edge_time<=0;
			mode<=0;
			cursor<=0;
			style<=0;
		end else begin
			if (sys_aux_advance) timer_phase<=!timer_phase;
			if (step) edge_time<=edge_time+1'b1;
			timer_wait<=(timer_wait || (slot3_sel && timers)) && !step;
			if (put && console) case (regno)
				0: mode<=mmio_wdata[1:0];
				1: cursor<=mmio_wdata[15:0];
				default: style<=mmio_wdata[15:0];
			endcase
		end
	end
	cons32_input_fifo fifo (.clk(clk_c),.reset(guest_reset),.push,.event_word,.front,.count,.dropped,
		.pop(hit && keyboard && !mmio_write && regno==1),.level_irq(level));
	genvar i;
	generate for (i=0;i<2;i++) begin : counters
		wire update=put && timers && offset[4]==i;
		cons32_timer timer (.clk(clk_c),.reset(guest_reset),.advance(step),.data(mmio_wdata),
			.write_period(update && regno==0),.acknowledge(update && regno==2),
			.period(period[i]),.remaining(remaining[i]),.pending(pending[i]),.expiry(expiry[i]));
	end endgenerate
	cons32_text_rows text_rows (.clk(clk_c),.clk_mem(!clk_c),.reset(guest_reset),.wr(put && text),
		.index,.lanes(mmio_lanes),.data(mmio_wdata),.q(text_q));
	cons32_boot_video boot_video (.cpu_clk(clk_c),.video_clk,.write_text(put && text),
		.word_index(index),.lanes(mmio_lanes),.data(mmio_wdata),.hs,.vs,.de,.rgb);
	cons32_irq interrupts (.clk(clk_c),.reset(guest_reset),.request(hit && interrupt),.write(mmio_write),
		.regno,.data(mmio_wdata[10:0]),.events(sources),.readback(flags),.refused,.irq(sys_aux_irq));
	wire readonly=mmio_write && (keyboard || (timers && regno==1));
	logic [31:0] data;
	always_comb begin
		data=0;
		if (text) data=text_q;
		else if (console) data=regno==0 ? {30'd0,mode} : {16'd0,regno==1 ? cursor : style};
		else if (interrupt) data={21'b0,flags};
		else if (timers) case (regno)
			0: data=period[offset[4]];
			1: data=remaining[offset[4]];
			default: data[0]=pending[offset[4]];
		endcase
		else case (regno)
			0: data[5:0]=count;
			1: data=front;
			default: data=dropped;
		endcase
	end
	cons32_csc_reply response (.clk(clk_c),.reset(guest_reset),.complete(hit),.fault(1'b0),
		.reason({2'b0,readonly || (interrupt && refused)}),.data,.status(slot3_status),.rdata(slot3_rdata));
endmodule

module cons32_csc_disk (
	input wire clk_c, guest_reset, readonly_image, buffer_wr,
	input wire [9:0] mount, ack,
	input wire [63:0] image_bytes,
	input wire [7:0] buffer_addr,
	input wire [15:0] buffer_data,
	output wire [15:0] buffer_q,
	output wire [31:0] sd_lba,
	output wire [9:0] sd_rd,sd_wr,
	input wire [15:0] mmio_addr,
	input wire [31:0] mmio_wdata,
	input wire [3:0] mmio_lanes,
	input wire mmio_write,
	input wire slot2_sel,
	output logic [31:0] slot2_rdata,
	output logic [1:0] slot2_status,
	input wire disk_aux_advance,
	output logic disk_aux_irq3
);
	wire [31:0] data;
	wire [2:0] reason;
	cons32_disk disk (.clk(clk_c),.clk_mem(!clk_c),.reset(guest_reset),.advance(disk_aux_advance),
		.list_start(1'b0),.list_target(32'd0),.idle(),.read_done(),.read_failed(),
		.selected(slot2_sel),.cmd(mmio_write ? 2'd2 : 2'd1),.offset({mmio_addr[7:0],2'b0}),
		.lanes(mmio_lanes),.data(mmio_wdata),.q(data),.refusal(reason),.irq_event(disk_aux_irq3),
		.mount,.readonly_image,.image_bytes,.sd_lba,.sd_rd,.sd_wr,.ack,.buffer_wr,.buffer_addr,.buffer_data,.buffer_q);
	cons32_csc_reply response (.clk(clk_c),.reset(guest_reset),.complete(slot2_sel),.fault(1'b0),
		.reason,.data,.status(slot2_status),.rdata(slot2_rdata));
endmodule
