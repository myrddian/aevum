// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_blitter (
	`include "blitter_ports.svh"
);
	// The CP has already checked surfaces and clipped rectangles. LINE retains signed endpoints.
	typedef enum logic [3:0] {PACK,INIT,COORD,ADDRESS,READ_SRC,READ_DST,WRITE_REQ,
		WAIT_MEM,NEXT_PIXEL,FINISH,FAIL,ABORTED} state_t;
	state_t state, access_type;
	logic [2:0] word_no;
	logic [31:0] head, first, source_pitch;
	logic [23:0] dest, dest_pitch;
	logic [11:0] max_x,max_y,x,y;
	logic signed [15:0] lx,ly;
	logic signed [18:0] err;
	logic [23:0] srow,drow,sa,da;
	logic [7:0] pixel,result;
	logic [3:0] beat;
	logic [7:0] saved;
	wire [31:0] w=issue_fwd.payload[31:0];
	wire [2:0] op=head[2:0];
	wire line_op=op==7;
	wire reverse_order=head[31];
	wire [7:0] colour=head[18:11];
	wire [1:0] mode=head[10:9];
	wire [12:0] bit_pos={1'b0,x}+{10'd0,head[30:28]};
	wire signed [16:0] delta_x=$signed({source_pitch[15],source_pitch[15:0]})-$signed({first[15],first[15:0]});
	wire signed [16:0] delta_y=$signed({source_pitch[31],source_pitch[31:16]})-$signed({first[31],first[31:16]});
	wire [15:0] dx=delta_x[16] ? -delta_x[15:0] : delta_x[15:0];
	wire [15:0] dy=delta_y[16] ? -delta_y[15:0] : delta_y[15:0];
	wire major_x=dx>=dy;
	wire [15:0] major=major_x ? dx : dy;
	wire [15:0] minor=major_x ? dy : dx;
	wire signed [18:0] accumulated=err+$signed({2'd0,minor,1'b0});
	wire minor_step=accumulated>0 || (accumulated==0 && !(major_x ? delta_y[16] : delta_x[16]));
	wire inside_line=!lx[15] && !ly[15] && lx[14:0]<={3'b0,max_x} && ly[14:0]<={3'b0,max_y};
	wire req=state==READ_SRC || state==READ_DST || state==WRITE_REQ;
	wire reading_src=(state==WAIT_MEM ? access_type : state)==READ_SRC;
	wire [2:0] space=reading_src ? head[5:3] : head[8:6];
	wire [23:0] addr=reading_src ? sa : da;
	wire [3:0] be=state==WRITE_REQ ? 4'd1<<addr[1:0] : 4'd0;
	wire local_ram=space!=0;
	wire take=local_ram ? local_copy_rev.ready : transfer_rev.take;
	wire terminal=local_ram ? local_copy_rev.done : transfer_rev.last;
	wire fault=local_ram ? local_copy_rev.fault : transfer_rev.fault;
	wire selected=transfer_rev.give && beat==addr[6:3];
	wire [7:0] returned=read_data_fwd.data[{addr[2:0],3'b0}+:8];
	wire [7:0] value=local_ram ? local_copy_rev.data[{addr[1:0],3'b0}+:8] :
					 selected ? returned : saved;
	wire one_bit=value[~bit_pos[2:0]];
	wire [7:0] expanded=op!=6 ? value : one_bit ? colour : head[26:19];
	wire [7:0] fill_value=(op==5 || line_op) ? colour : pixel;
	assign copy_fwd.ready=!reset && state==PACK;
	assign copy_fwd.done=!reset && (state==FINISH || state==FAIL);
	assign copy_fwd.fault=!reset && state==FAIL;
	assign local_copy_fwd.valid=!reset && req && local_ram;
	assign local_copy_fwd.space=space[1:0]-2'd1;
	assign local_copy_fwd.word_index=addr[15:2];
	assign local_copy_fwd.be=be;
	assign local_copy_fwd.data={4{result}};
	assign transfer_fwd.valid=!reset && req && !local_ram;
	assign transfer_fwd.word_index=addr[23:2];
	assign transfer_fwd.be=be;
	assign transfer_fwd.data={4{result}};

	always_ff @(posedge clk) begin
		if (reset) begin
			word_no<=0;
			state<=PACK;
		end else case(state)
			PACK: if (issue_fwd.valid && issue_fwd.op==3) begin
				word_no<=word_no+3'd1;
				case(word_no)
					0: head<=w;
					1: first<=w;
					2: dest<=w[23:0];
					3: source_pitch<=w;
					4: dest_pitch<=w[23:0];
					default: begin
						max_x<=w[11:0]; max_y<=w[23:12];
						word_no<=0;
						state<=INIT;
					end
				endcase
			end
			INIT: begin
				lx<=first[15:0]; ly<=first[31:16];
				err<=-$signed({3'b0,major});
				x<=reverse_order ? max_x : 0;
				y<=reverse_order ? max_y : 0;
				state<=COORD;
			end
			COORD: begin
				srow<=source_pitch[23:0]*y;
				drow<=dest_pitch*{12'd0,(line_op ? ly[11:0] : y)};
				state<=line_op && !inside_line ? NEXT_PIXEL : ADDRESS;
			end
			ADDRESS: begin
				sa<=first[23:0]+srow+(op==6 ? {14'b0,bit_pos[12:3]} : {12'b0,x});
				da<=dest+drow+{12'b0,(line_op ? lx[11:0] : x)};
				result<=colour;
				if (line_op || op==5)
					state<=mode==0 ? WRITE_REQ : READ_DST;
				else
					state<=READ_SRC;
			end
			READ_SRC,READ_DST,WRITE_REQ: if (take) begin
				access_type<=state;
				beat<=0;
				state<=WAIT_MEM;
			end
			WAIT_MEM: begin
				if (!local_ram && transfer_rev.give) begin
					if (selected) saved<=returned;
					beat<=beat+4'd1;
				end
				if (terminal) begin
					if (fault) state<=FAIL;
					else if (access_type==WRITE_REQ) state<=NEXT_PIXEL;
					else if (access_type==READ_SRC) begin
						pixel<=expanded; result<=expanded;
						if ((op==4 && value==colour) || (op==6 && head[27] && !one_bit))
							state<=NEXT_PIXEL;
						else state<=mode==0 ? WRITE_REQ : READ_DST;
					end else begin
						case(mode)
							1: result<=value^fill_value;
							2: result<=value&fill_value;
							default: result<=value|fill_value;
						endcase
						state<=WRITE_REQ;
					end
				end
			end
			NEXT_PIXEL: begin
				state<=COORD;
				if (line_op) begin
					if ({ly,lx}==source_pitch) state<=FINISH;
					if (major_x || minor_step) lx<=lx+(delta_x[16] ? -16'sd1 : 16'sd1);
					if (!major_x || minor_step) ly<=ly+(delta_y[16] ? -16'sd1 : 16'sd1);
					err<=minor_step ? accumulated-$signed({2'd0,major,1'b0}) : accumulated;
				end else if (x==(reverse_order ? 12'd0 : max_x)) begin
					x<=reverse_order ? max_x : 0;
					if(y==(reverse_order ? 12'd0 : max_y)) state<=FINISH;
					else y<=reverse_order ? y-12'd1 : y+12'd1;
				end else x<=reverse_order ? x-12'd1 : x+12'd1;
			end
			FAIL,ABORTED: state<=ABORTED;
			default: state<=PACK;
		endcase
	end
endmodule
