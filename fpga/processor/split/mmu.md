<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact MMU RTL contract

The split CPU owns the translations. CPU and CSC retain their existing
physical interface. The default kernel starts in supervisor mode and runs
programs protected. Only the trusted MMU microcode image exposes protected entry.
[ADR 0069](../../../archive/adr/0069-resumable-protected-entry.md) records
resumable exits, SYSCALL, TLB retention and trapped devices. The microcode
implements the first two without an RTL change, and the TLB retention below is
the RTL part.

## Transactions

All state changes on the rising CPU edge. Reset discards both translation
caches and the walk, clears the root and selects supervisor mode. The CPU
supplies the virtual instruction head and explicit data address. Return
stack operations use the address before a pop or after a push decrement.
The instruction lookup also checks the successor word, including a change
of page. Its byte offsets index the existing instruction RAMs. Use only
permitted physical tags to consume hits, install lines and issue requests.
A denied instruction is consumed only at dispatch. A redirected fault
cannot trap. The execution pipe drains before an explicit access or trap.

Each TLB has 16 direct-mapped slots. Directory and leaf indices each use
ten bits. Entries are little-endian 32-bit words in aligned 4 KiB physical
pages of main RAM. A directory entry contains the leaf base and bit 0
valid. A leaf entry contains the frame base, X, W, U and V in bits 3..0.
Kernel software clears all reserved bits. Reject absent frames before
issuing the next read. User virtual page zero always faults. No user
access can target physical ROM or devices. W+X is invalid.

The walker uses a third owner on the existing CPU bus. A miss captures
the VPN. A registered read request stays stable until accepted. The
shared bus completes one transaction at a time. A matching dirty data
word overrides a stale memory reply. A walk never fills the instruction
cache. Drain accepted reads on cancellation. Discard their results on a
change of privilege or map. Explicit data has priority at walk selection.
Only trusted software may edit tables. Keep them pinned, exclude DMA,
and flush both TLBs after edits, including permission changes.

Only a user lookup can miss, so only user mode starts a walk and every
entry holds a user translation. Supervisor lookups bypass both TLBs and
never install an entry. Write permission is checked on every lookup. The
U, X and frame results recorded at installation depend only on the leaf
word and on which TLB requested it. Translations therefore survive `leave`
and ENTER. Only reset, a ROOT write, a CTRL write with FLUSH set and a CTRL
write that clears ENABLE invalidate both TLBs. `leave` and ENTER still
cancel an outstanding walk, so a reply requested under the old privilege
never installs an entry.

## Internal signals

| Owner | Signal group | Meaning |
|---|---|---|
| CPU | clk, reset, root_write, ctrl_write, enter, leave, control_value[32] | Trusted control on retirement or exception |
| Fetch | front[32], need_head, need_tail, redirect | Virtual lookup and permission miss requests |
| CPU | data_va[32], data_access, storing | Virtual data lookup and access kind |
| MMU | user_mode, enabled, root[32] | Active privilege, protected entry enable and physical root |
| MMU | head_pa[32], tail_pa[32], data_pa[32] | Translated physical addresses |
| MMU | head_status[3], tail_status[3], data_status[3] | 0 success, 1 miss, 2 absent, 3 permission, 4 frame range, 5 bus error |
| MMU | walk_request, walk_addr[32] | Physical word read for the CPU bus |
| CPU | walk_accept, walk_done, walk_error, walk_data[32] | Bus ownership and coherent reply |

The MMU has 142 input bits and 172 output bits including clock and reset.
Internal tags and replacement state do not cross the port. No added board
pins. The page tables and TLBs are independent of the installed RAM size.

## CPU control ABI

The split native profile (`CONS32_SPLIT_NATIVE`) accepts the privileged
stack-v6-mmu context instructions below. Use `make build/native-stack-v6-mmu.c32u`.
The standard stack-v6 image keeps the reserved slots trapped. The CPU
owns these registers. No bus address, CSC command or device link is added.
Reset selects supervisor physical addressing with translation disarmed.
The user address space covers 4 GiB regardless of physical RAM size. While
user mode is active the microcode's RAM-end checks use 4 GiB (ADR 0073).

| Selector | RDCTX (push) | WRCTX (consume TOS) |
|---|---|---|
| 24 | ROOT, physical page directory base | Replace ROOT, invalidate both TLBs and clear branch history. Alignment and range checked on translation. |
| 25 | Last user exception status | ENTER at a virtual PC. If disabled, take native trap 11 before popping or jumping. |
| 26 | Faulting virtual byte address including a failing continuation word | Reserved |
| 27 | Instruction PC or interrupted dispatch PC | Reserved |
| 28 | Sequential NPC or dispatch PC for a failed fetch | Reserved |
| 29 | CTRL | Set ENABLE and optionally invalidate both TLBs |
| 30 | Reserved | RESUME a saved user continuation from a frame address. If disabled, take native trap 11 before popping. |
| 31 | Reserved | Reserved |

| CTRL bit | Name | Access | Meaning |
|---|---|---|---|
| 0 | ENABLE | R/W | Arm translated user entry. Supervisor accesses always remain physical. Clearing it invalidates translations. |
| 1 | FLUSH | write one, reads zero | Invalidate both TLBs at retirement. Write 3 to flush while keeping ENABLE set. |
| 31–2 | Reserved | read zero, writes ignored | Software writes zero. |

Write ROOT, install a trusted trap frame, set CTRL to 1, then write the
user PC to ENTER. Entry to user mode and a trap back to supervisor keep
translations and branch history. Switch processes by writing ROOT. The enable latch survives a trap. User code cannot access
context registers. The zero-page guard and W^X are unconditional.
An invalidation discards pending fills and drains any accepted walk.
It does not evict the physically tagged data or instruction caches.

Status bit 7 marks a user exception. Bit 4 marks a frontend event and
bit 3 marks a data write. The low three bits use the translation errors
above plus 6 for a privileged instruction or software trap and 7 for an
interrupt. Existing trap frames retain their own reason. In this prototype
user interrupts go to the trusted fault path, not the legacy IRQ handler
that would push a PC on the caller's stack. User context access, HALT,
interrupt controls, vector setup, PAIRSET and WAITIRQ are privileged.

User memory errors and privilege checks enter microcode vector 7. The
native trap prologue also switches to supervisor mode before accessing
the frame on a software trap. Kernel code must install SETTVEC with a
protected frame, trusted handler and recovery stacks before entering
user mode. Entry preserves the current register file after popping the
target. The kernel must stage only intended operands and virtual stack
state. Every user exit saves the live operands and the user's IE in an
extended 340-byte trap frame. RESUME restores them, the stacks and bounds,
frees the frame and enters user mode at the frame's PC word. SYSCALL
(opcode 52) delivers reason 16 with the frame PC at the next instruction.
The [protected profile](../../../spec/isa/native-v6.md#optional-protected-cpu-profile)
defines the frame and both instructions. The microcode keeps the user
state flag in scratchpad A53: bit 1 while a user continuation is active,
bit 0 its IE. ENTER and RESUME set it and the user exit clears it.
There is no process scheduler, automatic page-in or restart of partially
completed block operations here. Trusted software must never map kernel,
table or reserved frames into an untrusted address space. The hardware
enforces permissions and installed bounds, not ownership.

## Physical paths and timing

* The MMU checks the head and successor separately. Passing both physical
  addresses into the cache preserves arbitrary page crossings at 0xFFE.
  Read indices still use only page offsets. A missing permission or TLB
  entry overrides cached instruction data. A physical write snoops both
  physical words. Only reset and a ROOT write clear the predictor and
  return history. Prediction is advisory: resolution compares each
  predicted head with the dispatch PC, and `leave` and ENTER still drop
  the tracked prediction and flush the fetch queue. The sequential CSC continuation stays disabled in user mode.
* The [data path](../compact/cons32_data_path.sv) owns the existing
  physical data cache, probe forwarding and word selection. Only a
  permitted translation can enable an operand hit or a dirty store.
  Page reads share the same coherent lookup. On a walk completion edge
  the probe still describes a table word, so another miss must wait
  before selecting a victim. Physical DMA sees the existing dirty probes.
* Bus owner WALK is a word read with all byte lanes enabled. A fill
  takes a directory read and a leaf read unless the first stage faults.
  Backpressure holds the registered address. A redirect drops a speculative
  walk and drains any already accepted read. No exception is delivered
  from a discarded reply. Privilege changes cancel the walk and keep both
  TLBs. Root and CTRL invalidations clear them.
* At 16 MiB the internal physical data path has 351 input and 410 output
  bits. The CPU bus unit adds two outputs, the fetch unit adds 74 inputs
  and 37 outputs, and the I-cache accepts the 32-bit successor address.
  These wires remain inside the existing CPU boundary. The 32 MiB data
  path adds one dirty tag bit. See the [generated inventory](../../mister/compact-ports.md).

## Physical cache bank interface

Each CPU data-cache and CSC bank owns one unreset array of tagged words.
The cache controller supplies clk, write (one bit each), dest, lookup
(7 bits each on the CPU, 9 on the CSC) and data. The bank returns q.
Data and q each carry 45 CPU bits or 44 CSC bits at 16 MiB, one more
at 32 MiB. A rising edge with write set commits data at dest. The falling
edge samples lookup and returns that word until the next falling edge.
A read of the same index half a cycle after a write sees the new value.
There are no simultaneous edges, stalls, replies or fault signals.
The CSC sweeps its valid bits and the CPU resets separate validity and
dirty maps. Only valid entries can be consumed. The physical tags, byte
lanes and ownership decisions stay in the parent cache.

## Verification

`make test-mmu-model` runs the same guests on the C reference model through the emulator, with
the same pass conditions and the retain read counts
([protected profile v1](../../../spec/microarchitecture/protected-profile-v1.md)).

Run `sh fpga/test/compact/test.sh --mmu` with the same GUEST_BUILD directory
as the split CPU fixed tests. It needs the native-stack-v6-mmu microcode and
shell disk. The guest fixtures are temporary. The unit test
drives stalls, redirects, root replacement during an outstanding read,
permission checks on hits and physical errors. A second unit test keeps
entries through `leave` and ENTER with no walk, denies a user store on a
kept read-only entry, drains a leaf read across a privilege change and
refills after ROOT, FLUSH and a cleared ENABLE. The integrated runs use
the CPU, real CSC, graphics and audio endpoints and SDRAM pin models
with the shortened power-on clear. They validate supervisor recovery,
CTRL readback, trap 11 on disabled entry, high virtual PCs, RAM aliases,
cross-page instructions, the return stack, dirty updates, rejected and mapped device-numbered VAs,
permission faults and invalid frames. The resumable guests from
`mmu_resume.py` make system calls at live depths 0, 1, 63 and 64 and check
the result, stacks, bounds and IE after RESUME. Two timer interrupts preempt
a user loop that must still reach the uninterrupted result. A handler
emulates trapped word, byte and halfword loads and stores on shadow RAM and
resumes at NPC. A bus error while RESUME reads its frame stops the machine
with Memory_Error, and a fault while the frame is busy stops it with TRAP 12.
SYSCALL in supervisor mode takes reason 11. The null guest prints the
clocks between user entries for four null system calls: 209 per call once
warm, 200 of them in supervisor mode, against 216 before TLB retention. The
retain guest re-enters user mode from its trap handler five times and prints the
page-table reads of each residency: 6, then 0 after a trap and CTRL=1, then 4
after each of ROOT, FLUSH and a cleared ENABLE. Last, the real kernel built with
its system call dispatcher (`build/kernel-protected-test.c32n`,
[kernel v16](../../../spec/abi/kernel-v16.md)) boots, ends a protected program that writes its
own text and runs another through system calls, copy-in and copy-out, refused pointers and
services, and timer interrupts, then halts with 1. It prints the cheapest user round trip, a
warm `TaskId` call answered in the user exit vector: 481 clocks, 446 of them outside user mode
(2,340 before the fast path; the bare RESUME round trip is 209). The bench checks that no user
transaction can reach physical MMIO. Both RAM configurations run the same
cases. See [build 77](../../../archive/mister-builds/compact-77.md) for fitted
resources, timing and isolation checks with the RAM-based caches. Run
`sh fpga/test/compact/bank.sh /path/to/quartus/eda/sim_lib/altera_mf.v`
to check cache word timing against the Intel simulation library.
