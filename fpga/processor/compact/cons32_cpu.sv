// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
(* altera_attribute = "-name ALLOW_ANY_RAM_SIZE_FOR_RECOGNITION ON" *)
module cons32_cpu #(parameter bit ARBITRATED_BUS = 0, CSC = 0, PIPELINE = 0,
        WRITEBACK = 0, TIMEBASE = 0, parameter integer RAM_BITS=24) (
	input logic clk, reset, host_hold,
	input logic control_we, dispatch_we,
	input logic [11:0] program_addr,
	input logic [63:0] program_data, edge_time,
	output logic program_accepted,
	input logic bus_ready, bus_error, bus_refused, irq, deny_own, deny_prefetch,
	input logic [7:0] refusal_reason,
	input logic [31:0] bus_rdata,
	input logic [95:0] bus_extra,
	input logic [3:0] bus_mask,
	input logic probe, probe_clean, snoop_line,
	output wire [3:0] probe_mask,
	output wire [127:0] probe_data,
	output wire [RAM_BITS-12:0] probe_tag,
	output wire probe_dirty, cache_dirty,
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
	localparam bit PROTECTED=PIPELINE && CSC && WRITEBACK;
	logic [11:0] pc;
	logic [2:0] flags, native_length;
	logic [3:0] fault;
	logic [63:0] clocks, mir;
	wire [63:0] ctx_clock = TIMEBASE ? edge_time : clocks; // Clock context reads the machine timebase.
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
	initial begin
		for (int i=0; i<4096; i++) control_store[i] = 64'h6000000000000000;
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
	logic first_native;
	wire pipe_busy, pipe_issued, pipe_commit, pipe_pending;
	wire [1:0] pipe_operation;
	wire [31:0] pipe_value;
	generate if (PIPELINE) begin : integrated
		cons32_native_pipe pipe (
			.clk,.reset,.hold(host_hold),.first(first_native),.ir,.operand,.live,.tos,.nos,
			.busy(pipe_busy),.issued(pipe_issued),.commit(pipe_commit),.pending(pipe_pending),
			.operation(pipe_operation),.value(pipe_value));
	end else begin : sequential
		assign {pipe_busy,pipe_issued,pipe_commit,pipe_pending,pipe_operation,pipe_value}=0;
	end endgenerate
	wire executing = !pipe_busy && !host_hold && (phase == EXECUTE || phase == BUS_WAIT);
	wire stopped = phase == HALTED || phase == FAULTED;
	logic waiting, address_valid;
	wire reset_fill = phase == FETCH && !waiting;
	wire store_open = reset || reset_fill || stopped;
	wire word_valid;
	cons32_word_valid #(.PRIVATE_OPERANDS(1),.MMU(PROTECTED)) program_check(.word(program_data), .valid(word_valid));
	wire write_control = store_open && control_we && word_valid;
	wire write_dispatch = store_open && dispatch_we && program_addr < 1024 && program_data <= 4096;
	assign program_accepted = write_control || write_dispatch;
	always_ff @(posedge clk) begin
		if (write_control) control_store[program_addr] <= program_data;
	end

	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] a_regs [0:255];
	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] m_regs [0:15];
	logic [255:0] a_valid;
	// Full-cycle asynchronous scratch read. The preceding retirement writes at the rising edge.
	wire [31:0] a_data = a_regs[a_addr];
	logic [15:0] m_valid;
	wire [31:0] deep_value, ctx_value, legacy_ctx;
	// Extended selectors are visible to trusted microcode only.
	logic [31:0] trap_va, trap_pc, trap_next;
	logic [7:0] trap_status;
	wire enabled;
	assign ctx_value=(!PROTECTED || user_mode || a_addr<24) ? legacy_ctx :
		a_addr==24 ? root : a_addr==25 ? {24'b0,trap_status} :
		a_addr==26 ? trap_va : a_addr==27 ? trap_pc : a_addr==28 ? trap_next : {31'b0,enabled};
	wire [31:0] l = l_sel == 3 ? deep_value : l_sel == 2 ? nos : l_sel == 1 ? tos :
		a_valid[a_addr] ? a_data : 0;
	logic [31:0] source_m, value;
	wire [2:0] alu_flags;
	wire own_done, data_hit, store_hit, bus_done, replace_dirty, retire, response_valid;
	wire [31:0] victim_addr, fetch_data, local_addr, cached_data, response_data;
	logic evicting;
	assign own_done=bus_done && !evicting;
	localparam bit BUFFERED=PIPELINE && CSC;
	wire [31:0] read_data=BUFFERED ? response_data : bus_rdata;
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
	wire direct_return=BUFFERED && rpop && op==1 && writes_npc && !mir[10];
	wire [31:0] m=rpop && (BUFFERED || own_done) ? read_data : source_m;
	wire multiply = op==11 || op==14 || op==15;
	wire [31:0] ordinary;
	wire [2:0] ordinary_flags;
	wire signed [63:0] product;
	wire product_valid;
	cons32_alu alu (.op,.l,.m(direct_return ? 32'd0 : m),.position(pos),.width_minus_one(width_m1),
		.value(ordinary),.flags(ordinary_flags));
	wire [31:0] slice = op==11 ? product[31:0] : op==14 ? product[63:32] : product[47:16];
	assign value = multiply ? slice : ordinary;
	assign alu_flags = multiply ? {1'b0,slice[31],slice==0} : ordinary_flags;
	wire [31:0] writeback = mem == 1 ? read_data : mem == 3 ? (read_data >> {value[1:0],3'b0}) & 255 : value;
	(* ramstyle = "MLAB, no_rw_check" *) logic [11:0] returns [0:31];
	wire [6:0] conditions = {~flags[2],flags[2],~flags[1],flags[1],~flags[0],flags[0],1'b1};
	wire taken = seq != NEXT && conditions[cond];
	wire [31:0] field = (source_m >> pos) & (32'hffffffff >> (31 - width_m1));
	wire [12:0] index_sum = {1'b0,target} + {3'b0,field[9:0]};
	wire [9:0] native_index;
	wire table_wait, native_missing, indexed_missing, index_overflow, load_mir;
	wire [9:0] index_used;
	wire [11:0] dispatch_target;
	cons32_dispatch #(.PIPELINE(PIPELINE)) dispatch_unit (
		.clk, .clear(reset || load_mir || retire), .executing, .indexed_op(seq==DISPATCH && !waiting),
		.we(write_dispatch), .write_index(program_addr[9:0]), .write_entry(program_data[12:0]),
		.opcode(native_index[7:0]), .index_sum, .index_used, .target(dispatch_target),
		.native_missing, .indexed_missing, .overflow(index_overflow), .table_wait
	);
	wire [11:0] next_pc = !taken ? pc + 12'd1 : seq == JUMP || seq == CALL ? target :
		seq == RET ? returns[return_depth[4:0]-5'd1] : seq == DISPATCH ? dispatch_target : pc + 12'd1;
	wire prefetch_done, failed, refused, explicit_reply, free_after_sample, fetching;
	wire [2:0] stack_vector;
	wire [1:0] reg_fault;
	wire indexed = l_sel == 3 || (space_write && (dest == 30 || dest == 31));
	wire bad_depth = indexed && a_addr == 255 && !operand_valid;
	wire bad_entry = bad_depth || (m_sel == 21 && !operand_valid) ||
		(!native_mode && (seq == WAITIRQ || (seq == NATIVE && taken && !writes_npc)));
	wire [3:0] entry_fault = bad_entry ? 1 : ((!taken || seq == CALL) && (&pc)) ? 2 :
		(taken && seq == CALL && return_depth == 32) ? 5 : (taken && seq == RET && return_depth == 0) ? 6 : 0;
	wire memory_error, walking, walk_done;
	wire mul_wait = multiply && !product_valid;
	wire storing=rpush || mem==2 || mem==4;
	wire complete=BUFFERED ? response_valid || (own_done && storing) : own_done || (multiply && rpop);
	wire poll_ok = !table_wait && !mul_wait && (!own_needed || complete);
	wire [31:0] effective;
	logic [31:0] address_latch;
	wire align_word=op==13 && pos==0 && width_m1==1 && m_sel==16;
	// The split CPU translates a registered address. TOS is already a register.
	wire from_top=op==0 && l_sel==1;
	wire slow_address=CSC && mem!=0 && (BUFFERED ? !from_top : op!=0 && op!=1 && op!=2 && !align_word);
	wire [31:0] ram_address=BUFFERED ? (from_top ? tos : address_latch) :
		op==0 ? l : op==1 ? source_m : op==2 ? l+source_m : align_word ? {l[31:2],2'b00} : address_latch;
	assign effective=!CSC || mem==0 ? value : ram_address;
	wire await_operand=((mul_wait && !rpop) || (slow_address && !address_valid));
	wire at_poll = executing && !table_wait && entry_fault == 0 && stack_vector == 0;
	wire issue_bus = !WRITEBACK || (!fetching && !walking && !evicting);
	wire [3:0] retire_fault;
	wire [31:0] data_va=rpop ? rsp : rpush ? rsp-4 : CSC ? ram_address : effective;
	wire [31:0] data_pa, head_pa, tail_pa, front, root, walk_addr;
	wire [2:0] head_status, tail_status, data_status, fetch_reason;
	wire [127:0] refill_data;
	wire [3:0] refill_mask;
	wire need_head, need_tail, walk_request, user_mode, leave, walk_accept;
	wire data_access=at_poll && !await_operand && own_needed && !response_valid && !(rpop && multiply && product_valid);
	wire ctx_wr=retire && space_write && dest==29 && !user_mode;
	wire enter_op=PROTECTED && space_write && dest==29 && a_addr==25;
	wire entering=ctx_wr && enter_op && enabled;
	wire root_write=PROTECTED && ctx_wr && a_addr==24;
	generate if (PROTECTED) begin : protected_cpu
		cons32_mmu #(.RAM_BITS(RAM_BITS)) mmu (
			.clk,.reset,.root_write,.ctrl_write(ctx_wr && a_addr==29),
			.enabled,.enter(entering),.leave,.control_value(writeback),
			.front,.data_va,.need_head,.need_tail,.redirect(flush),.data_access,.storing,
			.walk_accept,.walk_done,.walk_error(bus_error || bus_refused),.walk_data(fetch_data),
			.user_mode,.root,.head_pa,.tail_pa,.data_pa,.head_status,.tail_status,.data_status,
			.walk_request,.walk_addr);
	end else begin : physical_cpu
		assign {head_status,tail_status,data_status,walk_request,walk_addr,user_mode,enabled,root}=0;
		assign head_pa=front;
		assign tail_pa={front[31:2],2'b0}+4;
		assign data_pa=data_va;
	end endgenerate
	assign memory_error=(failed && !prefetch_done) || (data_access && data_status>1);
	cons32_data_path #(.ENABLED(BUFFERED),.WRITEBACK(WRITEBACK),.RAM_BITS(RAM_BITS)) datapath (
		.clk,.reset,.available_now(at_poll && !await_operand && !deny_own && data_status==0),
		.fetching,.walking,.own_done,.failed,.refused,.rpop,.rpush,.evicting,.bus_done,.retire,
		.probe,.external_write,.probe_clean,.snoop_line,.mem,.bus_command,.bus_lanes,.bus_mask,
		.data_pa,.bus_addr,.effective,.source_m,.bus_rdata,.bus_wdata,.external_addr,.bus_extra,
		.response_valid,.response_data,.data_hit,.store_hit,.replace_dirty,.cache_dirty,.probe_dirty,.cached_data,.local_addr,
		.victim_addr,.fetch_data,.probe_tag,.probe_mask,.probe_data,.refill_mask,.refill_data);
	// Retry after invalidation so a queued eviction cannot overwrite a newer DMA store.
	wire issue = data_status==0 && issue_bus && !(WRITEBACK && snoop_line && replace_dirty) &&
		at_poll && !memory_error && !poll_ok && !await_operand && free_after_sample && !deny_own;
	assign retire_fault = taken && seq == DISPATCH && index_overflow ? 3 :
		taken && seq == DISPATCH && indexed_missing ? 4 : ((taken && seq == TRAP) || (enter_op && !enabled)) ? 8 : 0;
	assign retire = at_poll && !memory_error && poll_ok && retire_fault == 0;
	wire [3:0] cpu_fault = !executing ? 0 : entry_fault != 0 ? entry_fault : stack_vector != 0 ? 0 :
		memory_error ? 7 : poll_ok ? retire_fault : 0;
	wire vector_memory = cpu_fault == 7 && (fault_vector || user_mode) && native_mode;
	wire vector_stack = executing && entry_fault == 0 && stack_vector != 0;
	wire wake = !host_hold && phase == IRQ_WAIT && irq;
	wire sleep_irq = retire && seq == WAITIRQ && ie;
	wire halt = retire && seq == HALT;

	wire start_own = issue && own_needed && !own_done && !data_hit && !store_hit && !response_valid;
	// A dirty collision consumes an ordinary CSC write transaction.
	// Keep the victim until acknowledgement. A dependent read then retries.
	wire evict=start_own && replace_dirty;
	always_ff @(posedge clk) begin
		if (reset || bus_done) evicting<=0;
		else if (evict) evicting<=1;
	end
	wire own_store = retire && own_done && !refused && (mem == 2 || mem == 4);
	wire [1:0] read_need = (l_sel==2 || m_sel==20) ? 2 : (l_sel==1 || m_sel==19) ? 1 : 0;
	wire [2:0] destination = !space_write ? 0 : dest==16 ? 1 : dest==17 ? 2 :
		dest==30 ? 3 : dest==31 ? 4 : 0;
	wire [31:0] depth = a_addr == 255 ? operand : {24'd0,a_addr};
	wire file_commit=retire || pipe_commit;
	wire [1:0] file_operation=pipe_commit ? pipe_operation : mir[15:14];
	wire [1:0] file_need=pipe_commit ? 2'd0 : read_need;
	wire file_indexed=!pipe_commit && indexed;
	wire [2:0] file_destination=pipe_commit ? 3'd1 : destination;
	wire [31:0] file_value=pipe_commit ? pipe_value : writeback;
	cons32_operand_file operands (.clk,.reset,.retire(file_commit),.operation(file_operation),.read_need(file_need),
		.indexed(file_indexed),.depth,.destination(file_destination),.value(file_value),
		.tos,.nos,.deep_value,.live,.fault(reg_fault));
	assign stack_vector = reg_fault!=0 ? {1'b0,reg_fault} :
		rpop && rsp==rs_base ? 3 : rpush && rsp==rs_limit ? 4 : 0;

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

	// The first JZ micro-op tests and pops TOS. Resolve using the same pre-pop value.
	wire fast_jz=PIPELINE && first_native && ir==8'h0f && operand_valid;
	wire branch_zero=fast_jz && tos==0;
	wire m_write=fast_jz || (space_write && dest<16);
	wire [3:0] m_index=fast_jz ? 4'd5 : dest[3:0];
	wire native_step = pipe_issued || (!host_hold && waiting) ||
		(retire && (fast_jz || (taken && (seq == NATIVE || (seq == WAITIRQ && !ie)))));
	wire ie_after = retire && space_write && dest == 26 ? writeback[0] : ie;
	wire vector_after = retire && space_write && dest == 27 ? writeback[0] : fault_vector;
	wire [3:0] dispatch_fault;
	wire prefetch_request, admitted, bad_slot, take_irq, flush;
	wire [31:0] prefetch_addr, fetch_fault_address, dispatch_pc;
	wire cpu_snoop = own_store || (retire && (rpush || (response_valid && storing)));
	wire fetch_memory_fault = dispatch_fault == 7;
	wire user_fetch=user_mode && (take_irq || bad_slot || dispatch_fault!=0);
	wire vector_fetch = user_fetch || (fetch_memory_fault && vector_after && (native_mode || (retire && writes_npc)));
	// The trusted software trap prologue clears FAULT_VECTOR before its first frame access.
	wire trap_entry=vector_stack || (retire && space_write && dest==27 && !writeback[0]);
	assign leave=user_mode && (vector_memory || vector_fetch || trap_entry);
	wire [31:0] report_addr=user_mode ? data_va : bus_addr;
	always_ff @(posedge clk) begin
		if (reset) {trap_va,trap_pc,trap_next,trap_status}<=0;
		else if (leave) begin
			trap_va<=user_fetch ? fetch_fault_address : trap_entry ? ir_address : data_va;
			trap_pc<=user_fetch ? dispatch_pc : ir_address;
			trap_next<=user_fetch ? dispatch_pc : npc;
			trap_status<={3'b100,user_fetch,!user_fetch && storing,
				take_irq ? 3'd7 : user_fetch ? fetch_reason : trap_entry ? 3'd6 :
				data_status>1 ? data_status : 3'd5};
		end
	end
	wire fatal = (cpu_fault != 0 && !vector_memory) || (dispatch_fault != 0 && !vector_fetch);
	cons32_fetch #(.PIPELINE(PIPELINE),.RAM_BITS(RAM_BITS)) fetch_unit (
		.user_mode,.entering,.leave,.head_pa,.tail_pa,.head_status,.tail_status,.front,.need_head,.need_tail,.fetch_reason,
		.defer_event(pipe_pending), .abort_native(vector_memory || vector_stack || wake),
		.clk, .reset, .root_write, .set_npc(entering || (retire && (writes_npc || branch_zero))),
		.new_npc(fast_jz ? operand : direct_return ? read_data : writeback), .dispatch(native_step && !entering),
		.discard_operand(vector_memory || vector_stack || wake || fatal || sleep_irq || (retire && (m_sel == 21 || halt))),
		.sleep(sleep_irq), .interrupt_pending(ie_after && irq),
		.snoop(cpu_snoop), .snoop_addr(response_valid ? local_addr : bus_addr),
		.snoop_length(32'd4), .external_write,
		.external_addr(CSC ? {external_addr[31:4],4'd0} : external_addr), .external_length, .fetching,
		.arriving(prefetch_done), .bus_addr, .bus_rdata(fetch_data),
		.refill_data, .refill_mask, .bus_error(failed), .entry_missing(native_missing),
		.request(prefetch_request), .request_addr(prefetch_addr), .dispatch_index(native_index),
		.admitted, .bad_slot, .take_irq, .flush, .dispatch_fault, .fault_addr(fetch_fault_address), .dispatch_pc,
		.native_mode, .operand_valid, .npc, .ir, .ir_address, .operand, .queued, .native_count, .native_length
	);
	cons32_context context_unit (
		.clk, .reset, .retire, .ctx_write(space_write && dest == 29), .read_clock_lo(m_sel == 30 && a_addr == 15),
		.explicit_reply((explicit_reply && !evicting) || ((data_hit || store_hit) && mem!=0)), .refused,
		.store(bus_command == 2), .vector_memory,
		.fetch_memory_fault(fetch_memory_fault || user_fetch),
		.selector(a_addr), .reason(refusal_reason), .value(writeback), .address(report_addr),
		.ir_address, .fetch_fault_pc(dispatch_pc), .fetch_fault_address, .clocks(ctx_clock),
		.ctx_value(legacy_ctx), .fault_count,
		.fault_first, .fault_kind, .fault_control, .fault_reply, .fault_cause, .fault_address, .fault_pc, .clock_high_latch
	);
	wire busy_next;
	assign next_busy = busy_next;
	// Cached fetch cannot issue on a refill edge. Only the stream chains reads.
	assign continue_fetch = CSC && !PIPELINE && !user_mode && !entering && prefetch_done &&
		busy_next && !start_own && !flush && !failed;
	assign next_edge = clocks[31:0] + 1'b1;
	assign stopping = halt || fatal;
	assign walk_accept=walk_request && !host_hold && !deny_own && bus_command==0 &&
		!start_own && !stopped && !halt && !sleep_irq && !fatal;
	cons32_cpu_bus #(.ARBITRATED_BUS(ARBITRATED_BUS),.HOLD_IDLE(PIPELINE)) bus_unit (
		.clk, .reset, .host_hold, .ready(bus_ready && !host_hold), .bus_error, .bus_refused, .refusal_reason, .fault_control,
		.halt_bus(stopped || halt || sleep_irq || fatal), .cancel_prefetch(flush || leave),
		.allow_prefetch(!(WRITEBACK && at_poll && own_needed && fetching) && !deny_prefetch &&
		!leave && !reset_fill && (phase != IRQ_WAIT || wake)),
		.want_prefetch(prefetch_request),
		.start_own, .prefetch_addr,.start_walk(walk_accept),.walk_addr,.walking,.walk_done,
		.address(evict ? victim_addr : data_pa), .m_data(evict ? cached_data : rpush ? effective : m),
		.mem, .rpush, .evict,
		.own_done(bus_done), .prefetch_done, .failed, .refused, .explicit_reply, .free_after_sample,
		.fetching, .busy_next, .command(bus_command), .lanes(bus_lanes), .addr(bus_addr), .data(bus_wdata),
		.waited(bus_waited)
	);

	wire load_native = admitted || take_irq || bad_slot;
	assign load_mir = (!host_hold && reset_fill) || wake || vector_stack || vector_memory || vector_fetch || load_native ||
		(retire && !native_step && !sleep_irq && !halt);
	wire [11:0] load_addr = reset_fill ? 0 : vector_memory || vector_fetch ? 7 : wake || take_irq ? 6 :
		vector_stack ? {9'b0,stack_vector} : bad_slot ? 5 : admitted ? dispatch_target : next_pc;
	// Keep reset on the valid bit so Quartus infers the synchronous control store.
	logic [63:0] fetched_word;
	logic mir_loaded;
	wire mul_start = at_poll && !memory_error && mul_wait && (!rpop || (BUFFERED ? response_valid : own_done));
	cons32_mul mult (.clk,.clear(reset || load_mir || retire),.start(mul_start),.l,.m,
		.valid(product_valid),.product);
	always_ff @(posedge clk) begin
		if (reset || load_mir || retire) address_valid <= 0;
		else if (at_poll && !memory_error && slow_address && !mul_wait && !address_valid) begin
			address_latch <= value;
			address_valid <= 1;
		end
	end
	always_ff @(posedge clk) begin
		if (reset) first_native<=0;
		else if (load_mir || retire || pipe_issued || fatal) first_native<=admitted;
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
		if (!reset && retire && m_write) m_regs[m_index] <= fast_jz ? operand : writeback;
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
			if (take_irq || wake || leave) ie <= 0;
			else ie <= ie_after;
			fault_vector <= vector_after;
			if (retire) begin
				a_operand <= l;
				m_operand <= m;
				if (kind == 1) a_valid[dest] <= 1;
				if (m_write) m_valid[m_index] <= 1;
				if (mir[10]) flags <= alu_flags;
				if (taken && seq == DISPATCH) last_dispatch <= index_used;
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
			event_code <= (retire || pipe_commit) ? 2 : fatal ? 3 : 1;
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
