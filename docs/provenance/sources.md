<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Source provenance

The Phase 1 C, Odin, demonstration microprogram and tests are independently written from the CONS-32 specification. Historical implementations, firmware images, documentation artwork and third-party libraries were reviewed as references. The Phase 1 implementation bundles no external source files.

| Material and origin | Evidence and reuse decision |
| --- | --- |
| MIT AI Memos 444 and 528, MIT AI Laboratory | Published technical references. Cite for architecture and history. No permission to import related firmware or RTL was inferred. [Memo 444](https://hdl.handle.net/1721.1/5751) · [Memo 528](https://hdl.handle.net/1721.1/5718) |
| CADR tape snapshot, assembled and released by Brad Parker | Parker identifies a particular recovered release covered by a license from MIT. Its linked license could not be verified in readable form during this investigation. Keep that release and its license separate from FPGA code, emulator sources, other tape releases and historical load bands. [Release](https://unlambda.com/mit/index.html) · [License file](https://unlambda.com/mit/LICENSE) |
| cpus-cadr and cpus-caddr, Brad Parker | The reviewed repository listings showed no top-level license. Original MIT drawings, generated Verilog, authored RTL and included vendor IP could have different terms. Use the projects as research references. [cpus-cadr](https://github.com/lisper/cpus-cadr) · [cpus-caddr](https://github.com/lisper/cpus-caddr) |
| usim, originally Brad Parker with later maintenance on Tumbleweed | The project's documentation identifies its origin. A usable repository-wide license was unverified. Treat individual files and historical guest images as separate provenance inquiries before reuse. [usim](https://tumbleweed.nu/r/usim/doc/trunk/README.md) |
| LM-3 system and linked documentation, Tumbleweed | A distinct CADR restoration and guest software tree. Availability of the mirror provides no licensing conclusion for its contents. [LM-3 source tree](https://tumbleweed.nu/r/sys/index) |
| Symbolics 3600 Technical Summary, Symbolics | Research reference for tagged architecture and stack hardware. No firmware or source incorporated. [Technical summary](https://www.bitsavers.org/pdf/symbolics/3600_series/3600_TechnicalSummary_Feb83.pdf) |
| J1 paper, James Bowman | Research reference for compact stack datapaths. RTL and later forks each require their own license check if reused. [EuroForth 2010](https://www.complang.tuwien.ac.at/anton/euroforth/ef10/proceedings.html) |
| TempleOS and HolyC, Terry A. Davis | The author's credits describe a public-domain release and list exceptions and outside material, including a Cyrillic font obtained without permission. Check any future file candidate individually. [Credits](https://www.templeos.info/Wb/Doc/Credits.DD.HTML) |
| Odin toolchain and standard library | Project license is BSD 3-Clause. Odin's shipped standard library supplies JSON, I/O and allocation facilities. CONS-32 does not vendor it. [Odin license](https://github.com/odin-lang/Odin/blob/master/LICENSE) |
| SDL2 and the SDL2 bindings distributed with Odin | Unix builds use a system SDL2 (tested 2.32.70) via Odin `dev-2026-06:285f6d87b`. The Windows package copies `vendor/sdl2/SDL2.dll` and its zlib license from the selected Odin distribution (tested with SDL 2.0.16 from [Odin dev-2026-06 for Windows](https://github.com/odin-lang/Odin/releases/tag/dev-2026-06), revision `7ab61e4`). [SDL2 license](https://www.libsdl.org/license.php) · [Odin SDL2 bindings](https://github.com/odin-lang/Odin/tree/285f6d87b/vendor/sdl2) |
| `vendor:microui` distributed with Odin | The host debugger's panels use microui (rxi's immediate-mode UI library, with Odin port changes by oskarnp and gingerBill) for input, focus, scrolling and widget layout, via Odin `dev-2026-06:285f6d87b` at `vendor/microui`. It is MIT licensed, and the license text is in that directory. CONS-32 neither vendors nor bundles it. [Odin microui](https://github.com/odin-lang/Odin/tree/285f6d87b/vendor/microui) · [microui](https://github.com/rxi/microui) |
| odin-mcp, RainerXE | The upstream repository declares MIT and documents a stdio server for the selected protocol revision. A native implementation using Odin's standard library keeps the prototype dependency-free and makes framing and execution limits explicit. [odin-mcp](https://github.com/RainerXE/odin-mcp) |
| MiSTer core template and system wrapper | The board build exports `sys/`, `rtl/pll*`, `Template.qsf` and `LICENSE` from [Template_MiSTer revision d6324f2](https://github.com/MiSTer-devel/Template_MiSTer/tree/d6324f239f43d3b357ddcd82326e10533e32af6e) into its working directory. The template distributes GPLv2 terms. Individual sources and Intel-generated IP retain their own notices. The project-owned CONS-32 wrapper and timing files live in `fpga/mister/`. For compact builds, `board_scaler.py` adapts the build copy of `sys/ascal.vhd` from the same revision. The TEMLIB 2018–2020 header permits distribution and use for any purpose and stays in that copy. The GHDL comparison takes expressions from the pinned source at test time. |
| SystemC, Verilator and Yosys | Phase 0 feasibility references. Future use requires pinned versions and the relevant tool and generated-code license review. [Accellera](https://www.accellera.org/activities/working-groups/systemc-synthesis) · [Verilator](https://verilator.org/guide/latest/) · [Yosys](https://yosyshq.readthedocs.io/projects/yosys/en/latest/using_yosys/synthesis/memory.html) |
| CONS-32 boot font (`assets/font8x16.txt`) | Original work of this project, drawn in-repository as text art. The ASCII glyphs 0x20–0x7E and the 0x01 smiley are drawn by hand, and the shades, box-drawing and block pieces in 0xB0–0xDF are constructed geometrically so that lines meet at the cell edges. Only the code page 437 character assignments are followed, and no existing font was consulted, copied or traced. Other codes are placeholder boxes. `tools/fontgen` converts it to `build/font8x16.h` at build time. |
| CONS-32 smooth boot font (`assets/font8x16-smooth.txt`) | A rendering of JetBrains Mono Regular, version 2.242, by The JetBrains Mono Project Authors ([source](https://github.com/JetBrains/JetBrainsMono)). The face is licensed under the SIL Open Font License 1.1 and its copyright notice declares no Reserved Font Name. The licence text is [assets/fonts/JetBrainsMono-OFL.txt](../../assets/fonts/JetBrainsMono-OFL.txt). The asset is a Modified Version under that licence, so it stays under the OFL 1.1 (REUSE.toml records this) rather than the project licence. `tools/fontsmooth/render.py` renders it from a local `JetBrainsMono-Regular.ttf` (the copy shipped with a JetBrains IDE's bundled runtime) at 4 x 4 supersampling; the build never runs it and the `.ttf` is not in the repository. Codes 0xB0–0xDF and the codes the face lacks are copied from the CONS-32 boot font above at full coverage. `tools/fontgen` converts the asset to `build/font8x16_smooth.h` at build time. |
| Game Boy Advance, Nintendo | Reference for tile, palette-bank, affine background and sprite concepts and the PA–PD names. CONS-32 defines its own register layout and encodings. |
| CONS-32 graphics demo artwork | Original project artwork generated procedurally in [examples/graphics](../../examples/graphics). |
| CONS-32 Copper and Blitter showcase artwork | Original project logo tiles, sky, stars, stage and rotating octahedron generated by [the showcase guest program](../../system/graphics). |
| CONS-32 sound demo music and samples | `tools/modgen` generates the original Copper Steps score and its synthesized instruments. The score in `system/sound/synthdemo.HC` is also original. |
| Robo Maze soundtrack | Four original techno compositions. The [instrument kit](../../examples/lisp/robo-maze/kit.py) generates the drum, metal, chord and lead samples. The guest plays each [bass line](../../examples/lisp/robo-maze/bass-score.c) on the sound device. |
| SID voice control and C64 tracker effects | Commodore's sound chapter and Lasse Öörni's GoatTracker v2.72 manual are references for hardware envelopes and software-timed pitch, pulse and waveform tables. The LIBSND catalog, parameter curves and benchmark music are original. [Commodore sound chapter](https://www.commodore.ca/manuals/c64_programmers_reference/c64-programmers_reference_guide-04-programming_sound.pdf) · [GoatTracker manual](https://github.com/leafo/goattracker2/blob/master/readme.txt) |
| ProTracker finetune periods | Historical Amiga period values were cross-checked against `periodTable` in [pt2-clone's src/pt2_tables.c](https://raw.githubusercontent.com/8bitbubsy/pt2-clone/master/src/pt2_tables.c) by Olav Sørensen ([BSD 3-Clause](https://github.com/8bitbubsy/pt2-clone/blob/master/LICENSE)). The code uses the historical period values with its own lookup and replay routines. |
| MOD and later tracker effects | Format and playback research used [Sami Tammilehto's S3M technical notes](https://m64.io/chiptune-wiki/raw/scream-tracker-3/tech-utf8.txt), [Triton's XM format notes](https://modland.com/pub/documents/format_documentation/FastTracker%202%20v2.04%20%28.xm%29.html), [Jeffrey Lim's IT technical notes](https://github.com/schismtracker/schismtracker/wiki/ITTECH.TXT), and the [OpenMPT effect reference](https://wiki.openmpt.org/Manual:_Effect_Reference). The benchmark score and samples are original. |
| GNU GPLv3 and LGPLv3 license texts, Free Software Foundation | Both version 3 texts are dated 29 June 2007 and permit verbatim reproduction. The GNU Project's [GPLv3 text](https://www.gnu.org/licenses/gpl-3.0.txt) and [LGPLv3 text](https://www.gnu.org/licenses/lgpl-3.0.txt) are reproduced in [LICENSE](../../LICENSE) and [COPYING.LESSER](../../COPYING.LESSER). |
| C99 macro examples, ISO/IEC WG14 | The three `c99_*.c` preprocessor fixtures and their corresponding `.expected` files in `tests/compiler/preproc/` include or reproduce portions of §6.10.3.5, examples 3, 4, 5 and 7. The project copyright notices do not claim these excerpts. [WG14 N1256](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1256.pdf) |

The FPGA sound port consulted the [C64 SID and Minimig Paula revisions recorded with the RTL](../../fpga/sound/README.md#reference-systems-and-integration-boundary).

Before any source import, record its exact revision and file paths, identify the applicable terms and notices, and check any separately licensed or generated material. See the [project license](../../README.md#license) for the terms covering original CONS-32 material.

## CPU cache reference

The split CPU caches use the architecture of UltraEmbedded's
[RISC-V top_cache_axi](https://github.com/ultraembedded/riscv/tree/master/top_cache_axi/src_v)
as prior art. Source files carry the BSD three-clause notice of
Ultra-Embedded.com. Reviewed Git blob IDs are listed below.

| File | Blob |
|---|---|
| icache.v | 7ede95dd45cb832e4d6d372f5e27171b7182115f |
| icache_tag_ram.v | 037a02081a6967307c85b2e71e7f1df4e12b7595 |
| dcache_core.v | 8f66da905cbbb63a6c7a6767064868caec9a2101 |
| dcache_core_tag_ram.v | ca2bbe6acbe919ab977ca1894224439d12f52167 |

The [CONS-32 implementation](../../fpga/processor/split/cache-ram.md)
uses original RTL. It follows parallel synchronous way lookups and
RAM-resident validity and dirty metadata. Its physical probes, partial
line fills, reset, replacement and bus protocol are specific to CONS-32.
No external source files or generated IP were imported.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
