// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
package v2_review_pkg;
	localparam int VRAM_BITS=24;
	typedef struct packed {
		logic [1:0] command;
		logic [31:0] address;
		logic [3:0] lanes;
		logic [31:0] wdata;
		logic list_owner;
	} guest_fwd_t;
	typedef struct packed {
		logic selected;
		logic ready;
		logic error;
		logic [2:0] reason;
		logic [31:0] rdata;
	} guest_rev_t;
	typedef struct packed {
		logic [2:0] deny_reason;
		logic stage_take;
	} authority_fwd_t;
	typedef struct packed {
		logic stage_glyph;
		logic graphics_release;
	} authority_rev_t;
	typedef struct packed {
		logic guest_due;
		logic vblank;
	} timebase_fwd_t;
	typedef struct packed {
		logic hold_guest;
		logic gfx_ready;
		logic irq9;
		logic irq10;
	} timebase_rev_t;
	typedef struct packed {
		logic [14:0] word_index;
		logic [3:0] be;
	} host_fwd_t;
	typedef struct packed {
		logic [31:0] data;
	} write_data_fwd_t;
	typedef struct packed {
		logic request;
		logic commit_io;
	} editing_fwd_t;
	typedef struct packed {
		logic initialized;
		logic ready;
		logic [31:0] data;
	} editing_rev_t;
	typedef struct packed {
		logic request;
		logic commit_io;
	} copper_bus_fwd_t;
	typedef struct packed {
		logic initialized;
		logic locked;
		logic [31:0] data;
	} copper_bus_rev_t;
	typedef struct packed {
		logic request;
		logic commit_io;
	} compose_bus_fwd_t;
	typedef struct packed {
		logic initialized;
		logic [31:0] data;
	} compose_bus_rev_t;
	typedef struct packed {
		logic request;
		logic commit_io;
	} palette_bus_fwd_t;
	typedef struct packed {
		logic initialized;
		logic [31:0] data;
	} palette_bus_rev_t;
	typedef struct packed {
		logic vblank;
	} blank_fwd_t;
	typedef struct packed {
		logic apply;
	} apply_fwd_t;
	typedef struct packed {
		logic enabled;
	} enabled_fwd_t;
	typedef struct packed {
		logic valid;
		logic [23:0] data;
	} view_fwd_t;
	typedef struct packed {
		logic busy;
		logic fault;
	} picture_fwd_t;
	typedef struct packed {
		logic commit;
		logic cancel;
		logic permit;
		logic replay;
		logic front;
		logic retire_ready;
		logic issue_hold;
	} dispatch_fwd_t;
	typedef struct packed {
		logic validating;
		logic pending;
		logic editable;
		logic started;
		logic running;
		logic complete;
		logic failed;
	} dispatch_rev_t;
	typedef struct packed {
		logic [1:0] event_kind;
		logic [31:0] data;
	} validation_fwd_t;
	typedef struct packed {
		logic valid;
		logic [1:0] op;
		logic [41:0] payload;
	} issue_fwd_t;
	typedef struct packed {
		logic ready;
		logic done;
		logic fault;
		logic [31:0] data;
	} shade_fwd_t;
	typedef struct packed {
		logic ready;
		logic done;
		logic fault;
	} copy_fwd_t;
	typedef struct packed {
		logic valid;
		logic [1:0] op;
		logic [3:0] mask;
		logic [63:0] payload;
	} local_fwd_t;
	typedef struct packed {
		logic ready;
		logic done;
		logic fault;
		logic [63:0] data;
	} local_rev_t;
	typedef struct packed {
		logic valid;
		logic [1:0] space;
		logic [13:0] word_index;
		logic [3:0] be;
		logic [31:0] data;
	} local_copy_fwd_t;
	typedef struct packed {
		logic ready;
		logic done;
		logic fault;
		logic [31:0] data;
	} local_copy_rev_t;
	typedef struct packed {
		logic initialized;
	} scrub_fwd_t;
	typedef struct packed {
		logic valid;
		logic [23:0] address;
		logic half;
	} demand_fwd_t;
	typedef struct packed {
		logic ready;
		logic done;
		logic fault;
		logic [15:0] data;
	} demand_rev_t;
	typedef struct packed {
		logic open;
		logic push;
	} upload_fwd_t;
	typedef struct packed {
		logic space;
		logic empty;
		logic fault;
	} upload_rev_t;
	typedef struct packed {
		logic restart;
		logic out_ready;
	} moves_fwd_t;
	typedef struct packed {
		logic out_valid;
		logic [31:0] out_data;
	} moves_rev_t;
	typedef struct packed {
		logic valid;
		logic [9:0] target;
		logic [31:0] data;
	} state_word_fwd_t;
	typedef struct packed {
		logic restart;
		logic wide;
		logic cancel;
	} scan_begin_fwd_t;
	typedef struct packed {
		logic available;
		logic done;
		logic fault;
	} scan_fwd_t;
	typedef struct packed {
		logic valid;
		logic [19:0] raster_offset;
	} indexed_fwd_t;
	typedef struct packed {
		logic ready;
		logic done;
		logic [7:0] raster;
	} indexed_rev_t;
	typedef struct packed {
		logic valid;
		logic copper;
		logic [7:0] entry;
	} colour_fwd_t;
	typedef struct packed {
		logic ready;
	} colour_rev_t;
	typedef struct packed {
		logic valid;
		logic [23:0] rgb;
	} rgb_fwd_t;
	typedef struct packed {
		logic ready;
	} rgb_rev_t;
	typedef struct packed {
		logic [63:0] data;
	} read_data_fwd_t;
	typedef struct packed {
		logic valid;
		logic [1:0] area;
		logic [16:0] line_addr;
		logic [63:0] data;
	} video_fwd_t;
	typedef struct packed {
		logic take;
		logic give;
		logic last;
		logic fault;
	} video_rev_t;
	typedef struct packed {
		logic valid;
		logic [16:0] line_addr;
	} fill_fwd_t;
	typedef struct packed {
		logic take;
		logic give;
		logic last;
		logic fault;
	} fill_rev_t;
	typedef struct packed {
		logic valid;
		logic [21:0] word_index;
		logic [3:0] be;
		logic [31:0] data;
	} transfer_fwd_t;
	typedef struct packed {
		logic take;
		logic give;
		logic last;
		logic fault;
	} transfer_rev_t;
	typedef struct packed {
		logic valid;
		logic [21:0] word_index;
		logic [31:0] data;
	} draining_fwd_t;
	typedef struct packed {
		logic take;
		logic visible;
		logic fault;
	} draining_rev_t;
	typedef struct packed {
		logic invalidate;
	} cache_fwd_t;
	typedef struct packed {
		logic check;
		logic [21:0] word_index;
		logic [3:0] be;
		logic upload_write;
	} protection_fwd_t;
	typedef struct packed {
		logic allow;
	} protection_rev_t;
	typedef struct packed {
		logic send;
		logic [1:0] area;
		logic [20:0] base;
		logic write;
		logic [63:0] data;
		logic [7:0] mask;
	} backend_fwd_t;
	typedef struct packed {
		logic ready;
		logic beat;
		logic [63:0] data;
		logic visible;
		logic error;
	} backend_rev_t;
	typedef struct packed {
		logic initialized;
	} startup_fwd_t;
	typedef struct packed {
		logic DDRAM_CLK;
		logic [7:0] DDRAM_BURSTCNT;
		logic [28:0] DDRAM_ADDR;
		logic DDRAM_RD;
		logic [63:0] DDRAM_DIN;
		logic [7:0] DDRAM_BE;
		logic DDRAM_WE;
	} ddram_fwd_t;
	typedef struct packed {
		logic DDRAM_BUSY;
		logic [63:0] DDRAM_DOUT;
		logic DDRAM_DOUT_READY;
	} ddram_rev_t;
	typedef struct packed {
		logic FB_EN;
		logic [4:0] FB_FORMAT;
		logic [11:0] FB_WIDTH;
		logic [11:0] FB_HEIGHT;
		logic [31:0] FB_BASE;
		logic [13:0] FB_STRIDE;
		logic FB_FORCE_BLANK;
	} scaler_fwd_t;
	typedef struct packed {
		logic FB_VBL;
		logic FB_LL;
	} scaler_rev_t;
endpackage
