// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Same A24 interface. Software validates the complete list before selection.
// A malformed instruction stops this bank for this frame. Prior moves stand.
module stream_copper (
	`include "copper_ports.svh"
);
	wire [12:0] idx=host_fwd.word_index[12:0];
	wire apply=apply_fwd.apply;
	logic initialized;
	logic [11:0] clear_addr;
	logic [1:0] requested,live;
	logic failed;
	logic [9:0] bad_index;
	wire write_en=initialized && copper_bus_fwd_commit_io && (|host_fwd.be);
	wire locked=copper_bus_fwd_request && !idx[12] && (|host_fwd.be) &&
				live[0] && live[1]==idx[11];
	wire [1:0] selection=(write_en && idx==4096) ? write_data_fwd.data[1:0] : requested;
	wire [1:0] next_live=selection[0] ? selection : 2'b00;
	wire edit=write_en && copper_bus_fwd_request && !idx[12] && !locked;
	wire [11:0] addr=initialized ? idx[11:0] : clear_addr;
	wire [3:0] lanes=!initialized ? 4'hf : edit ? host_fwd.be : 4'd0;
	wire [31:0] data=initialized ? write_data_fwd.data : 32'd0;
	logic [9:0] pc,row;
	logic [3:0] count;
	typedef enum logic [2:0] {IDLE,READ_HEAD,READ_VALUE,CHECK,HEADER,VALUE,BARRIER} state_t;
	state_t state;
	// One write port and one synchronous read port. Guest reads can preempt
	// a two-word fetch. Retry from its head before emitting either word.
	(* ramstyle="M10K, no_rw_check" *) logic [31:0] mem [0:4095];
	logic [31:0] fetch_q,head,value;
	wire host_read=copper_bus_fwd_request && !idx[12] && !(|host_fwd.be);
	wire [11:0] fetch_addr={live[1],pc,state==READ_VALUE};
	always_ff @(posedge clk) begin
		for(int b=0;b<4;b++)
			if(lanes[b]) mem[addr][b*8+:8]<=data[b*8+:8];
		fetch_q<=mem[host_read ? addr : fetch_addr];
	end

	wire [9:0] line_no=head[9:0];
	wire [9:0] target=head[19:10];
	// This device only drives the 256-entry raster palette.
	wire end_word=head==0 && fetch_q==0;
	wire malformed=head[31:20]!=12'h800 || line_no>=768 || line_no<row ||
		(line_no==row && count==8) || target[9:8]!=1 || |fetch_q[31:24] || (&pc);
	wire abort_move=state==CHECK && !end_word && malformed;
	wire restart=moves_fwd.restart;
	wire stop_now=reset || apply || restart;
	assign copper_bus_rev_initialized=initialized;
	assign copper_bus_rev_locked=locked;
	assign copper_bus_rev_data=!idx[12] ? fetch_q : !idx[0] ? {30'd0,requested} :
		{6'd0,bad_index,7'd0,failed,6'd0,live};
	assign enabled_fwd.enabled=initialized && (apply ? next_live[0] : live[0]);
	assign moves_rev.out_valid=!stop_now && (state==HEADER || state==VALUE || state==BARRIER);
	assign moves_rev.out_data=state==HEADER ? {22'd0,target} : state==VALUE ? value : 32'h3ff;

	always_ff @(posedge clk) begin
		if(reset) begin
			initialized<=0; clear_addr<=0; requested<=0; live<=0;
			failed<=0; bad_index<=0;
		end else if(!initialized) begin
			clear_addr<=clear_addr+1'b1;
			initialized<=&clear_addr;
		end else begin
			requested<=selection;
			if(apply) begin
				live<=next_live; failed<=0; bad_index<=0;
			end else if(!restart && abort_move) begin
				live<=0; failed<=1; bad_index<=pc;
			end
		end
	end
	// Stop fetching at END or error, but keep producing the row delimiters
	// the display driver needs. A future MOVE waits in head/value until due.
	logic exhausted;
	always_ff @(posedge clk) begin
		if(stop_now) begin
			state<=(!reset && restart) ? READ_HEAD : IDLE;
			row<=0; pc<=0; count<=0; exhausted<=0;
		end else if(host_read && (state==READ_HEAD || state==READ_VALUE)) begin
			state<=READ_HEAD;
		end else case(state)
			READ_HEAD: begin
				if(live[0]) state<=READ_VALUE;
				else begin exhausted<=1; state<=BARRIER; end
			end
			READ_VALUE: begin head<=fetch_q; state<=CHECK; end
			CHECK: begin
				value<=fetch_q;
				exhausted<=end_word || malformed;
				state<=end_word || malformed || line_no>row ? BARRIER : HEADER;
			end
			HEADER: if(moves_fwd.out_ready) state<=VALUE;
			VALUE: if(moves_fwd.out_ready) begin
				pc<=pc+1'b1; count<=count+1'b1; state<=READ_HEAD;
			end
			BARRIER: if(moves_fwd.out_ready) begin
				row<=row+1'b1; count<=0;
				if(row==767) state<=IDLE;
				else if(!exhausted && line_no==row+1'b1) state<=HEADER;
			end
			default: state<=IDLE;
		endcase
	end
endmodule
