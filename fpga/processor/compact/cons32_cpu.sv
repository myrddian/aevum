// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
(* altera_attribute = "-name ALLOW_ANY_RAM_SIZE_FOR_RECOGNITION ON" *)
module cons32_cpu #(parameter bit ARBITRATED_BUS = 0, CSC = 0) (
	input logic clk, reset, host_hold,
	input logic control_we, dispatch_we,
	input logic [11:0] program_addr,
	input logic [63:0] program_data,
	output logic program_accepted,
	input logic bus_ready, bus_error, bus_refused, irq, deny_own, deny_prefetch,
	input logic [7:0] refusal_reason,
	input logic [31:0] bus_rdata,
	input logic external_write,
	input logic [31:0] external_addr, external_length,
	output wire next_busy, stopping, continue_fetch,
	output wire [31:0] next_edge,
	output logic [1:0] bus_command,
	output logic [31:0] bus_addr, bus_wdata, bus_waited,
	output logic [3:0] bus_lanes,
	output logic [2:0] phase,
	output logic [1:0] event_code
);
	logic [11:0] pc;
	logic [2:0] flags, native_length;
	logic [3:0] fault;
	logic [63:0] clocks, mir;
	logic [31:0] npc, ir_address, operand, tos, nos, dsp, rsp, rs_limit, rs_base;
	logic [31:0] fault_address, fault_pc, fault_count, fault_first, fault_kind, fault_reply, fault_cause;
	logic [31:0] clock_high_latch;
	logic [63:0] native_count;
	logic [9:0] last_dispatch;
	logic [7:0] ir;
	logic [6:0] live;
	logic [5:0] return_depth;
	logic [1:0] queued;
	logic native_mode, operand_valid, ie, fault_vector, fault_control;
	logic [31:0] a_operand, m_operand;
	localparam [2:0] FETCH=0, EXECUTE=2, HALTED=3, FAULTED=4, BUS_WAIT=6, IRQ_WAIT=7;
	localparam [3:0] NEXT=0, JUMP=1, CALL=2, RET=3, NATIVE=4, DISPATCH=5, HALT=6, TRAP=7, WAITIRQ=8;
	logic [63:0] control_store [0:4095];
	(* ramstyle = "M10K, no_rw_check" *) logic [12:0] dispatch_store [0:1023];
	initial begin
		for (int i=0; i<4096; i++) control_store[i] = 64'h6000000000000000;
		for (int i=0; i<1024; i++) dispatch_store[i] = 13'd4096;
	end
	wire [3:0] seq = mir[63:60], op = mir[44:41];
	wire [2:0] cond = mir[59:57], mem = mir[13:11];
	wire [11:0] target = mir[56:45];
	wire [7:0] a_addr = mir[38:31], dest = mir[23:16];
	wire [4:0] m_sel = mir[30:26], pos = mir[9:5], width_m1 = mir[4:0];
	wire [1:0] kind = mir[25:24], l_sel = mir[40:39];
	wire space_write = kind == 2;
	wire writes_npc = space_write && dest == 18;
	wire rpush = space_write && dest == 21;
	wire rpop = m_sel == 26;
	wire own_needed = mem != 0 || rpush || rpop;
	wire executing = !host_hold && (phase == EXECUTE || phase == BUS_WAIT);
	wire stopped = phase == HALTED || phase == FAULTED;
	logic waiting;
	wire reset_fill = phase == FETCH && !waiting;
	wire store_open = reset || reset_fill || stopped;
	wire word_valid;
	cons32_word_valid #(.PRIVATE_OPERANDS(1)) program_check(.word(program_data), .valid(word_valid));
	wire write_control = store_open && control_we && word_valid;
	wire write_dispatch = store_open && dispatch_we && program_addr < 1024 && program_data <= 4096;
	assign program_accepted = write_control || write_dispatch;
	always_ff @(posedge clk) begin
		if (write_control) control_store[program_addr] <= program_data;
		if (write_dispatch) dispatch_store[program_addr[9:0]] <= program_data[12:0];
	end

	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] a_regs [0:255];
	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] m_regs [0:15];
	logic [255:0] a_valid;
	// Full-cycle asynchronous scratch read. The preceding retirement writes at the rising edge.
	wire [31:0] a_data = a_regs[a_addr];
	logic [15:0] m_valid;
	wire [31:0] deep_value, ctx_value;
	wire [31:0] l = l_sel == 3 ? deep_value : l_sel == 2 ? nos : l_sel == 1 ? tos :
		a_valid[a_addr] ? a_data : 0;
	logic [31:0] source_m, value;
	wire [2:0] alu_flags;
	wire own_done;
	always_comb begin
		case (m_sel)
			16: source_m = 0;
			17: source_m = 1;
			18: source_m = 4;
			19: source_m = tos;
			20: source_m = nos;
			21: source_m = operand;
			22: source_m = npc;
			23: source_m = {24'b0,ir};
			24: source_m = dsp;
			25: source_m = rsp;
			26: source_m = 0;
			27: source_m = {31'b0,ie};
			28: source_m = fault_address;
			29: source_m = ir_address;
			30: source_m = a_addr == 20 ? {25'd0,live} : ctx_value;
			31: source_m = fault_pc;
			default: source_m = m_valid[m_sel[3:0]] ? m_regs[m_sel[3:0]] : 0;
		endcase
	end
	// Dispatch cannot read the return stack. Isolate it from the completion payload.
	wire [31:0] m=rpop && own_done ? bus_rdata : source_m;
	wire multiply = op==11 || op==14 || op==15;
	wire [31:0] ordinary;
	wire [2:0] ordinary_flags;
	wire signed [63:0] product;
	wire product_valid;
	cons32_alu alu (.op,.l,.m,.position(pos),.width_minus_one(width_m1),
		.value(ordinary),.flags(ordinary_flags));
	wire [31:0] slice = op==11 ? product[31:0] : op==14 ? product[63:32] : product[47:16];
	assign value = multiply ? slice : ordinary;
	assign alu_flags = multiply ? {1'b0,slice[31],slice==0} : ordinary_flags;
	wire [31:0] writeback = mem == 1 ? bus_rdata : mem == 3 ? (bus_rdata >> {value[1:0],3'b0}) & 255 : value;

	(* ramstyle = "MLAB, no_rw_check" *) logic [11:0] returns [0:31];
	wire [6:0] conditions = {~flags[2],flags[2],~flags[1],flags[1],~flags[0],flags[0],1'b1};
	wire taken = seq != NEXT && conditions[cond];
	wire [31:0] field = (source_m >> pos) & (32'hffffffff >> (31 - width_m1));
	wire [12:0] index_sum = {1'b0,target} + {3'b0,field[9:0]};
	wire [9:0] native_index;
	// Both indices are produced by registered operands. DISPATCH cannot
	// consume a memory or RPOP response (see cons32_word_valid). Read
	// halfway through the instruction so control-store fetch still runs
	// at the next rising edge, without changing architectural cycle counts.
	wire [9:0] dispatch_addr = seq == DISPATCH && !waiting ? index_sum[9:0] : native_index;
	logic [12:0] entry;
	always_ff @(negedge clk) entry <= dispatch_store[dispatch_addr];
	wire [11:0] next_pc = !taken ? pc + 12'd1 : seq == JUMP || seq == CALL ? target :
		seq == RET ? returns[return_depth[4:0]-5'd1] : seq == DISPATCH ? entry[11:0] : pc + 12'd1;

	wire prefetch_done, failed, refused, explicit_reply, free_after_sample, fetching;
	wire [2:0] stack_vector;
	wire [1:0] reg_fault;
	wire indexed = l_sel == 3 || (space_write && (dest == 30 || dest == 31));
	wire bad_depth = indexed && a_addr == 255 && !operand_valid;
	wire bad_entry = bad_depth || (m_sel == 21 && !operand_valid) ||
		(!native_mode && (seq == WAITIRQ || (seq == NATIVE && taken && !writes_npc)));
	wire [3:0] entry_fault = bad_entry ? 1 : ((!taken || seq == CALL) && (&pc)) ? 2 :
		(taken && seq == CALL && return_depth == 32) ? 5 : (taken && seq == RET && return_depth == 0) ? 6 : 0;
	wire memory_error = failed && !prefetch_done;
	// Hold the MIR until both multiplier operands have a full execution cycle.
	wire mul_wait = multiply && !product_valid;
	wire poll_ok = !mul_wait && (!own_needed || own_done || (multiply && rpop));
	wire [31:0] effective;
	logic [31:0] address_latch;
	logic address_valid;
	wire align_word=op==13 && pos==0 && width_m1==1 && m_sel==16;
	wire slow_address=CSC && mem!=0 && op!=0 && op!=1 && op!=2 && !align_word;
	assign effective=!CSC || mem==0 ? value :
		op==0 ? l : op==1 ? source_m : op==2 ? l+source_m :
		align_word ? {l[31:2],2'b00} : address_latch;
	wire await_operand=((mul_wait && !rpop) || (slow_address && !address_valid));
	wire at_poll = executing && entry_fault == 0 && stack_vector == 0;
	wire issue = at_poll && !memory_error && !poll_ok && !await_operand && free_after_sample && !deny_own;
	wire [3:0] retire_fault = taken && seq == DISPATCH && index_sum >= 1024 ? 3 :
		taken && seq == DISPATCH && entry[12] ? 4 : taken && seq == TRAP ? 8 : 0;
	wire retire = at_poll && !memory_error && poll_ok && retire_fault == 0;
	wire [3:0] cpu_fault = !executing ? 0 : entry_fault != 0 ? entry_fault : stack_vector != 0 ? 0 :
		memory_error ? 7 : poll_ok ? retire_fault : 0;
	wire vector_memory = cpu_fault == 7 && fault_vector && native_mode;
	wire vector_stack = executing && entry_fault == 0 && stack_vector != 0;
	wire wake = !host_hold && phase == IRQ_WAIT && irq;
	wire sleep_irq = retire && seq == WAITIRQ && ie;
	wire halt = retire && seq == HALT;

	wire start_own = issue && own_needed && !own_done;
	wire own_store = retire && own_done && !refused && (mem == 2 || mem == 4);
	wire [1:0] read_need = (l_sel==2 || m_sel==20) ? 2 : (l_sel==1 || m_sel==19) ? 1 : 0;
	wire [2:0] destination = !space_write ? 0 : dest==16 ? 1 : dest==17 ? 2 :
		dest==30 ? 3 : dest==31 ? 4 : 0;
	wire [31:0] depth = a_addr == 255 ? operand : {24'd0,a_addr};
	cons32_operand_file operands (.clk,.reset,.retire,.operation(mir[15:14]),.read_need,
		.indexed,.depth,.destination,.value(writeback),.tos,.nos,.deep_value,.live,.fault(reg_fault));
	assign stack_vector = reg_fault!=0 ? {1'b0,reg_fault} :
		rpop && rsp==rs_base ? 3 : rpush && rsp==rs_limit ? 4 : 0;

	// RAM frame state has no alias into the private register file.
	always_ff @(posedge clk) begin
		if (reset) begin
			dsp <= 0;
			rsp <= 0;
			rs_limit <= 0;
			rs_base <= 0;
		end else if (retire) begin
			if (rpop) rsp <= rsp + 4;
			if (space_write) case (dest)
				19: dsp <= writeback;
				20: rsp <= writeback;
				21: rsp <= rsp - 4;
				24: rs_limit <= writeback;
				25: rs_base <= writeback;
				default: ;
			endcase
		end
	end

	wire native_step = (!host_hold && waiting) || (retire && taken && (seq == NATIVE || (seq == WAITIRQ && !ie)));
	wire ie_after = retire && space_write && dest == 26 ? writeback[0] : ie;
	wire vector_after = retire && space_write && dest == 27 ? writeback[0] : fault_vector;
	wire [3:0] dispatch_fault;
	wire prefetch_request, admitted, bad_slot, take_irq, flush;
	wire [31:0] prefetch_addr, fetch_fault_address, dispatch_pc;
	wire cpu_snoop = own_store || (retire && rpush);
	wire fetch_memory_fault = dispatch_fault == 7;
	wire vector_fetch = fetch_memory_fault && vector_after && (native_mode || (retire && writes_npc));
	wire fatal = (cpu_fault != 0 && !vector_memory) || (dispatch_fault != 0 && !vector_fetch);
	cons32_fetch fetch_unit (
		.clk, .reset, .set_npc(retire && writes_npc), .new_npc(writeback), .dispatch(native_step),
		.discard_operand(vector_memory || vector_stack || wake || fatal || sleep_irq || (retire && (m_sel == 21 || halt))),
		.sleep(sleep_irq), .interrupt_pending(ie_after && irq), .snoop(cpu_snoop), .snoop_addr(bus_addr),
		.snoop_length(32'd4), .external_write, .external_addr, .external_length, .fetching,
		.arriving(prefetch_done), .bus_rdata, .bus_error(failed), .entry_missing(entry[12]),
		.request(prefetch_request), .request_addr(prefetch_addr), .dispatch_index(native_index),
		.admitted, .bad_slot, .take_irq, .flush, .dispatch_fault, .fault_addr(fetch_fault_address), .dispatch_pc,
		.native_mode, .operand_valid, .npc, .ir, .ir_address, .operand, .queued, .native_count, .native_length
	);
	cons32_context context_unit (
		.clk, .reset, .retire, .ctx_write(space_write && dest == 29), .read_clock_lo(m_sel == 30 && a_addr == 15),
		.explicit_reply, .refused, .store(bus_command == 2), .vector_memory, .fetch_memory_fault,
		.selector(a_addr), .reason(refusal_reason), .value(writeback), .address(bus_addr),
		.ir_address, .fetch_fault_pc(dispatch_pc), .fetch_fault_address, .clocks, .ctx_value, .fault_count,
		.fault_first, .fault_kind, .fault_control, .fault_reply, .fault_cause, .fault_address, .fault_pc, .clock_high_latch
	);
	wire busy_next;
	assign next_busy = busy_next;
	// Offer only the sequential continuation selected by the registered bus.
	// The retiring explicit request or a redirect always wins over the stream.
	assign continue_fetch = CSC && prefetch_done && busy_next && !start_own && !flush && !failed;
	assign next_edge = clocks[31:0] + 1'b1;
	assign stopping = halt || fatal;
	cons32_cpu_bus #(.ARBITRATED_BUS(ARBITRATED_BUS)) bus_unit (
		.clk, .reset, .host_hold, .ready(bus_ready && !host_hold), .bus_error, .bus_refused, .refusal_reason, .fault_control,
		.halt_bus(stopped || halt || sleep_irq || fatal), .cancel_prefetch(flush),
		.allow_prefetch(!deny_prefetch && !reset_fill && (phase != IRQ_WAIT || wake)), .want_prefetch(prefetch_request),
		.start_own, .prefetch_addr,
		.address(effective), .m_data(m), .rsp, .mem, .rpush, .rpop,
		.own_done, .prefetch_done, .failed, .refused, .explicit_reply, .free_after_sample,
		.fetching, .busy_next, .command(bus_command), .lanes(bus_lanes), .addr(bus_addr), .data(bus_wdata),
		.waited(bus_waited)
	);

	wire load_native = admitted || take_irq || bad_slot;
	wire load_mir = (!host_hold && reset_fill) || wake || vector_stack || vector_memory || vector_fetch || load_native ||
		(retire && !native_step && !sleep_irq && !halt);
	wire [11:0] load_addr = reset_fill ? 0 : wake || take_irq ? 6 : vector_memory || vector_fetch ? 7 :
		vector_stack ? {9'b0,stack_vector} : bad_slot ? 5 : admitted ? entry[11:0] : next_pc;
	// Keep reset on the valid bit so Quartus infers the synchronous control store.
	logic [63:0] fetched_word;
	logic mir_loaded;
	wire mul_start = at_poll && !memory_error && mul_wait && (!rpop || own_done);
	cons32_mul mult (.clk,.clear(reset || load_mir || retire),.start(mul_start),.l,.m,
		.valid(product_valid),.product);
	always_ff @(posedge clk) begin
		if (reset || load_mir || retire) address_valid <= 0;
		else if (at_poll && !memory_error && slow_address && !mul_wait && !address_valid) begin
			address_latch <= value;
			address_valid <= 1;
		end
	end
	assign mir = mir_loaded ? fetched_word : 0;
	always_ff @(posedge clk) begin
		if (!reset && load_mir) fetched_word <= control_store[load_addr];
	end
	always_ff @(posedge clk) begin
		if (reset) begin
			pc <= 0;
			mir_loaded <= 0;
		end else if (load_mir) begin
			pc <= load_addr;
			mir_loaded <= 1;
		end
		if (!reset && retire && kind == 1) a_regs[dest] <= writeback;
		if (!reset && retire && space_write && dest < 16) m_regs[dest[3:0]] <= writeback;
		if (!reset && retire && taken && seq == CALL) returns[return_depth[4:0]] <= pc + 12'd1;
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			ie <= 0;
			fault_vector <= 0;
			return_depth <= 0;
			a_valid <= 0;
			m_valid <= 0;
			flags <= 0;
			a_operand <= 0;
			m_operand <= 0;
			last_dispatch <= 0;
		end else begin
			if (take_irq || wake) ie <= 0;
			else ie <= ie_after;
			fault_vector <= vector_after;
			if (retire) begin
				a_operand <= l;
				m_operand <= m;
				if (kind == 1) a_valid[dest] <= 1;
				if (space_write && dest < 16) m_valid[dest[3:0]] <= 1;
				if (mir[10]) flags <= alu_flags;
				if (taken && seq == DISPATCH) last_dispatch <= index_sum[9:0];
				if (space_write && dest == 28) return_depth <= 0;
				else if (taken && seq == CALL) return_depth <= return_depth + 1'b1;
				else if (taken && seq == RET) return_depth <= return_depth - 1'b1;
			end
		end
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			clocks <= 0;
			phase <= FETCH;
			waiting <= 0;
			fault <= 0;
			event_code <= 0;
		end else if (host_hold) begin
			event_code <= 0;
			if (phase == BUS_WAIT && fetching && flush) phase <= EXECUTE;
		end else if (stopped) event_code <= 0;
		else begin
			clocks <= clocks + 1'b1;
			waiting <= native_step && !load_mir && !fatal;
			event_code <= retire ? 2 : fatal ? 3 : 1;
			if (fatal) begin
				phase <= FAULTED;
				fault <= cpu_fault != 0 ? cpu_fault : dispatch_fault;
			end else if (halt) phase <= HALTED;
			else if (sleep_irq || (phase == IRQ_WAIT && !wake)) phase <= IRQ_WAIT;
			else if (load_mir) phase <= EXECUTE;
			else if (native_step) phase <= FETCH;
			else phase <= busy_next ? BUS_WAIT : EXECUTE;
		end
	end
endmodule
