<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Programs, shell and desktop

This page covers what you find when you boot ÆVUM 32: the files on the system disk, the console shell, the command-line tools, the applications and the GUI desktop that hosts them, and the demos. Every program here is an ordinary ELF object in `/BIN` or `/DEMO` that the kernel loads as a protected process, in an address space of its own. It reaches the machine only through the [kernel API](kernel-api.md) and the [libraries](libraries.md). The only special program is the session program that `/SYS/BOOT.CFG` names. The kernel starts it at boot and starts it again whenever it ends. That program is either the shell or the GUI.

## Disk images

The build produces two standard system disks. Both hold the same files and differ only in `/SYS/BOOT.CFG` (see [Sessions and SHELL](../decisions.md#sessions-and-shell)).

| Image | Session | Use |
| --- | --- | --- |
| `build/default.img` (also `build/system.img` and `build/gui.img`) | `SESSION=/BIN/GUI`, `USER=USER`, `THEME=FRIENDLY`, `DESKTOP=ON`, `TERM=ON` | Boots the object desktop. `make run-gui` starts it. |
| `build/shell.img` | `SESSION=/BIN/SHELL`, then `DESKTOP=ON`, `THEME=FRIENDLY`, `TERM=ON` for the GUI | Boots the console shell. Type `gui` to start the desktop from it. `make run-shell` starts it. |
| `build/liquid.img`, `build/afterglow.img`, `build/overtone.img`, `build/patchbay.img` | As `shell.img` | Copies of the shell disk for the demo targets. The matching `*-demo.img` sets the demo itself as the session program. |

The host tool `build/aevum-disk` formats each image and copies files into it, in the `build/system-v1.img` and `build/system-v2.img` rules of the [Makefile](../../Makefile) and in [make/gui.mk](../../make/gui.mk). The [toolchain page](toolchain.md) describes that tool.

`make CC=clang split-images` also builds the board's three-disk set ([make/volumes.mk](../../make/volumes.mk)):

| Image | Target | Mounted at | Holds |
| --- | --- | --- | --- |
| `build/boot0.vhd` | 0 | `/BOOT` | Only `/KERNEL`, which the disk loader reads; `/KERNEL.OLD` may be added as a fallback |
| `build/system0.vhd` | 1 | `/` | A copy of `default.img`: `/BIN`, `/SYS` and the rest |
| `build/user0.vhd` | 2 | `/HOME` | An empty disk for personal files |

The kernel mounts every disk the I/O adapter reports, up to ten, as described in [boot-and-kernel.md](boot-and-kernel.md#volumes). With one disk, as in the emulator's run targets, everything is on `/`. Each volume is FAT v3 of at most 65,536 sectors of 512 bytes, 32 MiB, and `aevum-disk` formats exactly that size (see [One SCSI-style adapter for every disk](../decisions.md#one-scsi-style-adapter-for-every-disk-owner) and [disks and their sizes](../hardware/devices.md#disks-and-their-sizes)). Directories and files use long names, and each entry has a change stamp. The tools print it and `make` compares it.

## The disk layout

The on-disk structure is drawn in [disk-and-fat.svg](../diagrams/disk-and-fat.svg). The tree a user sees is this:

| Path | Contents |
| --- | --- |
| `/README.TXT` | A one-screen tour of the disk ([source](../../system/README.TXT)). |
| `/BIN` | System programs: the shell, the tools, the editors, the compiler, the linker, `make`, the applications and `/BIN/GUI`. A bare command name finds programs here first. |
| `/BIN/TST` | Small test programs that the kernel integration tests run (`build/tst/*`). They are not meant for daily use. |
| `/DEMO` | Demos and games, their data files, BASIC examples (`*.BAS`), sample sources (`LOOP.C`, `SPRPLAY.C`, `START.C`, `START.LSP`, `SCORE.H`) and `README.TXT`, the demo index. |
| `/DEMO/LISP` | Sources and compiled modules (`*.LSP`, `*.C32M`) of the Lisp demos. |
| `/MUSIC` | MOD files for `modplay` (`TEST.MOD`) and RAILBALL's sound bank. |
| `/LISP` | The Lisp world's files: the compiler seed, compiler, prelude, conditions, media and cache modules, EMACS, and `DESKTOP.LSP` for the desktop Listener. |
| `/SYS/BOOT.CFG` | Boot settings: `SESSION=`, optionally `SERVICE=` ([boot](boot-and-kernel.md#bootcfg-and-the-session)), and for the GUI `USER=`, `THEME=`, `DESKTOP=`, `TERM=`, `SHADOWS=`, `DRAG=`, `RESIZE=`, `BENCH=`. |
| `/SYS/LIB` | Libraries that `ld` links: `LIBC.O`, the graphics stack (`LIBGFX.O`, `LIBG2.O`, `LIBGFXCORE.O`, `LIBG2DRV.O`, `LIBSCENE.O`, `LIBSCENE2.O`, `LIBTEXT.O`, `LIBDRAW.O`, `LIBPP.O`), `LIBMATH.O`, `LIBSND.O`, `LIBGUI.O`, `LIBKIT.O`, `LIBOBJ.O`, and CREATE's `CART.O`, `CARTMAIN.O` and `LISPCART`. See [libraries](libraries.md). |
| `/SYS/INCLUDE` | Headers for the on-machine compiler: the C runtime headers, `kernel.h`, `aevum_block.h`, LIBKIT's `kit.h` and `kit_window.h`, and CREATE's `cart.h`. |
| `/SYS/HELP` | One help page per program, plus `INDEX.TXT`, `DEMOS.TXT` and the Logo manual `LOGOBOOK.TXT` ([sources](../../system/help/)). |
| `/SYS/THEMES` | GUI themes: `WORK.THM` and `FRIENDLY.THM`. |
| `/SYS/CLASSES` | The class registry, one `NAME.CLS` text file a class ([sources](../../system/classes/), [format](../../spec/abi/objects-v1.md#class-files)). The [object server](#the-object-server) reads it. |
| `/SYS/ICONS` | `TOOLBAR.ICN`, LIBKIT's toolbar icons, on the GUI images only. |
| `/SYS/SOUND` | Synthesizer programs for `dsp`: `TONE.DSP` and `ECHO.DSP`. |
| `/SYS/PIXELS.TXT` | Programs that the GUI always runs in a pixel pane, one `PATH W H` line each. |
| `/SRC/T` | A small C project to try the on-machine toolchain: `cd /SRC/T`, `make`, then `./HELLO`. |
| `/SRC/KIT` | A small LIBKIT desktop program to build on the machine: `cd /SRC/KIT`, `make`, then `./NOTES`. |
| `/HOME` | Personal files. The GUI creates `/HOME/<user>/` with `BIN/`, `DESKTOP/`, `COMMANDS.TXT` and `HISTORY.TXT`. With the split images this is the user disk. |
| `/BOOT` | With the split images, the boot disk that holds `/KERNEL`. |
| `/WORK` | The project directory that the host shares through MCP. CREATE, MUSIC, PIXEL and Logo save their work here. |

`/WORK` is reachable from outside the machine. The MCP server's `fs.*` tools read and write it through the guest workspace bridge, which the kernel serves ([workspace-v1](../../spec/abi/workspace-v1.md), [MCP](../decisions.md#mcp)). The host never parses the disk itself. A `lisp --batch` report or a build log written under `/WORK` is therefore the easiest way to get a result back to an agent.

## The shell

`/BIN/SHELL` is the console shell. It is one HolyC32 translation unit, [system/shell/shell.HC](../../system/shell/shell.HC), with its parts included from the same directory. It prints a prompt, reads one line, runs it and loops. The kernel supervises it as the session program, so it comes back if it ends. In the GUI every text pane and every **Shell** window runs its own copy on its own virtual console; with `TERM=ON`, the default on the GUI images, that console is shown by [TERM](#term) (see [Virtual consoles are the only console model](../decisions.md#virtual-consoles-are-the-only-console-model-owner)). The on-machine reference is [SHELL.TXT](../../system/help/SHELL.TXT).

### Finding a command

The shell tokenises the whole line before it runs anything. Then it resolves the first word:

1. A **built-in** command, compared without case: `help`, `cd`, `cat`, `mkdir`, `rm`, `run`, `mem`, `ver`, `ps`, `kill`, `peek`, `poke` and `sym`.
2. A name ending in **`.LSP`** runs `/BIN/LISP` with the file and the rest of the line, and **`.BAS`** runs `/BIN/BASIC` with the file.
3. A name containing `/` is used as a path.
4. A **bare name** is tried as `/BIN/NAME`, then `/DEMO/NAME`, then `NAME` in the current directory.

The built-ins `help`, `cat`, `mkdir`, `rm` and `mem` are small versions of the tools with the same names. When you give them an option such as `-r`, more operands than they take, a redirect or `&`, the shell runs the full program from `/BIN` instead. `run NAME` always runs a program and prints its exit code, even on success. A plain command prints the exit code only when it is not zero.

| Built-in | What it does |
| --- | --- |
| `help [name]` | Lists the built-ins, or opens `/SYS/HELP/NAME.TXT` through `/BIN/HELP` |
| `cd path` | Changes the current directory |
| `cat path`, `mkdir path`, `rm path` | Shows a file, makes a directory, removes a file or empty directory |
| `run path [args] [&]` | Runs a program, in the background with `&` |
| `mem` | Runs `/BIN/MEM` |
| `ver` | Prints the kernel and shell versions |
| `ps`, `kill id` | Lists the live tasks (id, state, priority, name, heap pages) or kills one |
| `peek addr [count]`, `poke addr value` | Reads or writes words of physical RAM. Addresses are hex and must be word aligned and inside RAM. Only a shell in supervisor mode may use them |
| `sym name\|addr` | Shows the call address of an exported kernel name, or the export and offset a slot address falls in |

### Pipelines, redirects and jobs

- **Quoting.** Single or double quotes keep spaces and operators in one word. `""` is an empty argument, and `\|` and `\&` are literal characters.
- **Pipelines.** An unquoted `|` connects up to eight foreground programs. The kernel links them with bounded streams. Every stage runs a program, optionally written as `run NAME`, and none may end with `&`. Example: `cat "Build Notes.TXT" | grep 'needs review'`.
- **Redirects.** `> FILE` replaces a file with the last stage's output and `>> FILE` appends to it. The shell's own diagnostics and the exit status stay on the console. If the file changes on disk while the redirect is open, the shell reports it.
- **Jobs.** A standalone program can end with `&` to run at background priority. The shell prints `task N started` and returns to the prompt. A background program writes to the same console. The shell then reprints its prompt and draft without disturbing that text. Use `ps` and `kill N` to manage tasks. A foreground program gets the console's input until it exits, and Ctrl-C reaches it as a character.

Tasks, priorities and the stream calls are described in the [kernel API](kernel-api.md).

### Line editing and the clipboard

The editor in [line_edit.HC](../../system/shell/line_edit.HC) holds up to 512 characters. Left and Right move the caret, Home and End jump, and Delete erases. Up and Down recall the last 32 commands of this shell, and Down past the newest restores the draft. When the GUI resizes the pane, the shell reflows the draft to the new width.

Inside the GUI the shell uses the [session clipboard](../../spec/abi/libgui-v1.md#session-clipboard). Ctrl+C and Ctrl+X copy or cut the draft, and Ctrl+V pastes text at the caret. Pasted newlines and tabs become spaces, so a paste never runs a command. A paste that would exceed 512 characters, or that holds other control bytes, is refused.

### The monitor

`peek`, `poke` and `sym` make the shell a small machine monitor. The shell runs as a protected process, so physical RAM is not in its address space: `peek` and `poke` print `error: physical RAM requires supervisor mode` unless the shell was started privileged. They also refuse addresses at or above the size that the `RAM_SIZE` register reports, because the device range has side effects. `sym` works on the export slots of the shell's own address space. For deeper inspection use the host debugger or the MCP tools, which stop the clock and read physical memory (see [Host debugger](../decisions.md#host-debugger)).

## Command-line tools

The tools are HolyC32 programs in [system/tools](../../system/tools/), installed in `/BIN` (see [Utilities on the machine](../decisions.md#utilities-on-the-machine)). Options come before operands, and `--` ends the options in the file and text tools. `help NAME` prints the page. The table also lists the larger programs in `/BIN`, which are described later on this page.

| Command | What it does | Help |
| --- | --- | --- |
| `ls [-1Clt] [PATH...]` | Lists directories first, then files, in name order, in columns or long form | [LS.TXT](../../system/help/LS.TXT) |
| `cat [FILE...]` | Writes files in order, or copies a pipeline's input to its output | [CAT.TXT](../../system/help/CAT.TXT) |
| `more FILE` | Pages through a file, with a status line | [MORE.TXT](../../system/help/MORE.TXT) |
| `cp SRC DST` | Copies a file, into `DST/NAME` when DST is a directory | [CP.TXT](../../system/help/CP.TXT) |
| `mv SRC DST` | Moves or renames a file or directory | [MV.TXT](../../system/help/MV.TXT) |
| `rm [-r] PATH...` | Removes files and empty directories, or whole trees with `-r` | [RM.TXT](../../system/help/RM.TXT) |
| `mkdir [-p] PATH...` | Makes directories, with their parents under `-p` | [MKDIR.TXT](../../system/help/MKDIR.TXT) |
| `stat PATH...` | Shows type, size and FAT change stamp, the same version MCP `fs.stat` returns | [STAT.TXT](../../system/help/STAT.TXT) |
| `find [-d\|-f] [-l] ROOT [GLOB]` | Walks a tree and prints matching absolute paths | [FIND.TXT](../../system/help/FIND.TXT) |
| `grep [-i] [-n] [-v] [-r] PATTERN PATH...` | Prints lines holding literal text, recursively with `-r` | [GREP.TXT](../../system/help/GREP.TXT) |
| `search [-i] [-m] ROOT PATTERN [OFFSET]` | Finds a substring below ROOT and prints path, line and file version | [SEARCH.TXT](../../system/help/SEARCH.TXT) |
| `lines FILE FIRST [LAST]` | Prints a numbered range of lines | [LINES.TXT](../../system/help/LINES.TXT) |
| `cmp [-s] LEFT RIGHT` | Compares two files byte for byte | [CMP.TXT](../../system/help/CMP.TXT) |
| `hexdump [-r] [-s OFF] [-n COUNT] FILE` | Shows bytes in hex, or ELF sections, symbols and relocations | [HEXDUMP.TXT](../../system/help/HEXDUMP.TXT) |
| `fsck [0-9]` | Checks the system volume, or the disk in the target given, read-only and reports damage. It does not repair. | [FSCK.TXT](../../system/help/FSCK.TXT) |
| `classes [NAME \| --rescan]` | Lists the object classes, prints one as a class file, or has the [object server](#the-object-server) read them again | [CLASSES.TXT](../../system/help/CLASSES.TXT) |
| `mem` | Shows installed RAM, page-pool use, the largest free run, code pages and system heap | [MEM.TXT](../../system/help/MEM.TXT) |
| `help [NAME]` | Prints a help page, or the index | [HELP.TXT](../../system/help/HELP.TXT) |
| `vi [FILE]` | A full-screen vi-style editor in HolyC32 | [VI.TXT](../../system/help/VI.TXT) |
| `emacs [FILE]` | An Emacs-style editor written in system Lisp | [EMACS.TXT](../../system/help/EMACS.TXT) |
| `cc`, `ld`, `make` | Compile C or HolyC32, link objects, rebuild from a `MAKEFILE` ([toolchain](toolchain.md)) | [CC.TXT](../../system/help/CC.TXT), [LD.TXT](../../system/help/LD.TXT), [MAKE.TXT](../../system/help/MAKE.TXT) |
| `lisp` | The Lisp world: REPL, program runner and batch evaluator ([languages](languages.md)) | [LISP.TXT](../../system/help/LISP.TXT) |
| `basic [FILE.BAS]` | ÆVUM BASIC, a line-numbered BASIC with graphics and sound | [BASIC.TXT](../../system/help/BASIC.TXT) |
| `logo` | Logo with an animated turtle | [LOGO.TXT](../../system/help/LOGO.TXT) |
| `modplay` | Plays a MOD file, `/MUSIC/TEST.MOD` by default | [MODPLAY.TXT](../../system/help/MODPLAY.TXT) |
| `dsp info\|load\|play\|drop` | Loads and plays programs on the programmable synthesizer | [DSP.TXT](../../system/help/DSP.TXT) |
| `music`, `pixel`, `create` | The piano roll, the sprite studio and the game studio | [MUSIC.TXT](../../system/help/MUSIC.TXT), [PIXEL.TXT](../../system/help/PIXEL.TXT), [CREATE.TXT](../../system/help/CREATE.TXT) |
| `gui` | The GUI session program | [GUI.TXT](../../system/help/GUI.TXT) |
| `term [--classic] [--size WxH] [--type TEXT] [PROGRAM]` | A terminal window on the desktop, running SHELL by default | [TERM.TXT](../../system/help/TERM.TXT) |
| `about` | The desktop's About window | [ABOUT.TXT](../../system/help/ABOUT.TXT) |
| `files` | The file explorer | [FILES.TXT](../../system/help/FILES.TXT) |
| `shell` | The console shell | [SHELL.TXT](../../system/help/SHELL.TXT) |

`help demos` prints [DEMOS.TXT](../../system/help/DEMOS.TXT), and `help` alone prints [INDEX.TXT](../../system/help/INDEX.TXT).

### The workbench tools

`find`, `grep -r`, `cmp`, `stat`, `lines`, `search` and the `hexdump` table operations form the workbench ([workbench-v1](../../spec/tools/workbench-v1.md)). They let you develop on the machine itself, and they let an agent and a person work on the same files. `stat` and `search` print the FAT change stamp, which is the same version that MCP `fs.stat` and `fs.read` report. A host edit and a guest edit can therefore be checked against each other. The Lisp REPL adds `:describe` and `:find-definition`, which name the source path, line and stamp of a loaded definition.

## Applications

### TERM

`term` is the desktop's terminal, a LIBKIT program in [system/term](../../system/term/) ([TERM.TXT](../../system/help/TERM.TXT)). It opens a window, makes a virtual console sized to the window's body (80 × 30 cells by default, at most 128 × 64), runs a program on it, `/BIN/SHELL` unless you name another, and draws the console's cells as LIBKIT draw lists. The console follows the window's size.

- **Font.** The View menu chooses Smooth, the default, or Classic. Smooth is an 8 × 16 font rendered from JetBrains Mono with five shades of coverage, built into the program from [assets/font8x16-smooth.txt](../../assets/font8x16-smooth.txt). Classic is the machine's own 8 × 16 font, and `--classic` starts with it.
- **Input.** TERM pushes keys to its console with `ConPush`. Ctrl+Shift+C and Ctrl+Shift+V copy the selected cells and paste up to 4,096 bytes of clipboard text; plain Ctrl+C and Ctrl+V go to the program. A small thread, `TERMWAKE`, watches the console and wakes the window when its rows change. Its polls back off from 10 to 40 ms while nothing changes. While a full-screen program has the display, it polls once a second, so the program gets the processor.
- **History.** The scroll bar and the wheel show up to 128 lines that scrolled out, from the console's scrollback. A key returns to the live screen.
- **End.** When the program ends, the status line shows `done` and its exit code, and the window stays until you close it.

With `TERM=ON` in `BOOT.CFG`, the default on the GUI images, the desktop opens its console windows in TERM: each frame's first shell, the shell of `split`, the **Shell** object and command-line programs. In a tiled frame TERM fills the pane; on DESKTOP it is a floating window. If `/BIN/TERM` cannot start, a text pane opens instead. Logo, the programs in `/SYS/PIXELS.TXT` and the rescue console keep their own panes.

### ABOUT

`about` is the About window, a small LIBKIT program in [system/about](../../system/about/) ([ABOUT.TXT](../../system/help/ABOUT.TXT)). Choose **About AEVUM** in the System corner, or type `about` in the Run box. OK, Return, Escape and the close box close it.

| Row | Source |
| --- | --- |
| Kernel | `KernelRelease` |
| Display | The graphics feature registers for the device's name, and the desktop for the screen's size |
| Memory | `MemInfo`'s free pages, and the RAM installed from the `RAM_SIZE` register |
| Disk | `DiskFree`: free space on the system volume, whichever directory it was started from |
| Frame rate | The desktop: the frames in which it showed a change in the last second |
| Uptime | `TimeMs`, which starts again from zero after 49 days |

The figures are read once a second and only those that changed are drawn. A figure whose source does not answer has no row. The frame rate and the screen's size come from the GUI's [status request](../../spec/abi/libgui-v1.md#protocol), which only counts frames until somebody asks. The window's own clock makes one frame a second, so that is what a quiet desktop reads while it is open.

The GUI keeps one About window ([single_window.HC](../../system/gui/single_window.HC)). Choosing it again raises the open one, also when it is minimised. `about` typed in a shell runs the program directly, in a window of its own that the corner does not raise. A tiled frame such as MAIN has no System corner, but `about` in its Run box shows DESKTOP with the window, and F9 goes back. If `/BIN/ABOUT` is missing, the corner shows `could not start: /BIN/ABOUT` in the bar and the Run box `not found: about`. If it ends without a window, both show `ended without a window: /BIN/ABOUT`, or `No room for another window. Close one first` when no kernel port was left for it. With twelve windows open they show `Close a window first`, and a shell prints that there is no room for another window.

### Properties

`/BIN/PROPS PATH` ([system/props](../../system/props/)) is the Properties window of one desktop object, a LIBKIT program that the desktop starts from the object's right-click menu, from `desktop ID` in the Run box and from Lisp. [props.c](../../system/props/props.c) is the program, [view.c](../../system/props/view.c) draws the window and [entry.c](../../system/props/entry.c) asks the desktop.

It reads and changes the object through requests 8 to 10 of the [desktop port](../../spec/abi/libgui-v1.md#desktop-automation-port), so the desktop stays the only writer of descriptors. Once a second it reads the object again. If another program changed it, the window shows the new details, or refuses **Save** when something was edited here too. If the object is gone, only **Cancel** works. A full disk leaves the object as it was. The desktop keeps one window for each object, as it does for About. If `/BIN/PROPS` is missing, the bar shows `could not start: /BIN/PROPS`.

### Files

`/BIN/FILES [FOLDER]` ([system/files](../../system/files/), [FILES.TXT](../../system/help/FILES.TXT)) is the file explorer, a LIBKIT program with one window. The Files icon, any desktop object of class `folder` and `files FOLDER` in the Run box open it, or show the folder in the window that is already open. How to use it is in the [desktop guide](../guide/desktop.md).

| Part | Files |
| --- | --- |
| The disk: listing a folder, the tree, the Trash, copying | [folder.c](../../system/files/folder.c), [tree.c](../../system/files/tree.c), [trash.c](../../system/files/trash.c), [work.c](../../system/files/work.c), [path.c](../../system/files/path.c) |
| The window and its two tables | [view.c](../../system/files/view.c), [rows.c](../../system/files/rows.c), [menus.c](../../system/files/menus.c), [ask.c](../../system/files/ask.c), [drag.c](../../system/files/drag.c) |
| What the commands do | [command.c](../../system/files/command.c), [browse.c](../../system/files/browse.c), [edit.c](../../system/files/edit.c), [bin.c](../../system/files/bin.c) |
| Requests to the desktop, which starts the programs | [desk.c](../../system/files/desk.c) |

- **Opening.** A file opens by its class, whose `FILES=` in `/SYS/CLASSES` lists suffixes. If no class has it and it is text, it opens in EMACS. A `.OBJ` file on the desktop opens as its icon does.
- **Copies and moves** run on a second thread and can be stopped. A copy that fails or is stopped is removed. One that replaces a file is made beside it as `NEW.TMP`, and the old file stays until the new one is whole. A move to another disk deletes the original only after the whole copy is there.
- **The Trash** is the folder `/HOME/<user>/TRASH`. Its hidden file `FROM.LST` has a line for each item with the path it came from. The Trash is on the system disk, so what is on another disk can only be deleted for good.
- **Protected** are `/BIN`, `/SYS`, the folders of other disks, and the user's home folder, `DESKTOP` and `TRASH`. This guards against slips. The shell can still change them.
- **Damaged names.** The kernel lists no entry with a damaged name, so Files neither shows nor copies it. The folder it is in cannot be deleted, and Files says to run `fsck`. Where a Trash item came from is checked before it is put back.
- **Changes by other programs** show within about a second. The kernel keeps the allocation table of one disk at a time, so each check visits each disk once.
- **Limits.** A list shows the first 1,024 entries of a folder and says how many there are. One item is chosen at a time.

### EMACS and VI

`emacs` is an Emacs-style editor whose buffers, keymap and display are Lisp ([system/emacs](../../system/emacs/)). A small C launcher, `/BIN/EMACS`, starts a Lisp world and loads `/LISP/EMACS.LSP` or its compiled module. It opens UTF-8 files, has several buffers and a kill ring, and Alt-x opens the named-command prompt. On the desktop a **document** object opens in EMACS. `vi` is a separate full-screen editor written in HolyC32 ([system/tools/vi](../../system/tools/vi/)), with normal, insert and ex modes, search and undo.

### Lisp

`lisp` opens the native Lisp REPL. `FILE.LSP ARG...` compiles and runs a program in a fresh world, and `lisp --batch SOURCE REPORT` evaluates a file and writes a JSON report. The REPL, its debugger and MCP drive the same live world ([The Lisp world](../decisions.md#the-lisp-world)). On the desktop, the **Listener** object starts `lisp --desktop`. That world has the desktop library loaded, so it can find, inspect, open and shadow desktop objects and install live `desktop-open` methods for whole object classes ([Desktop Listener](../../spec/lang/lisp-v1.md#desktop-listener)). The language itself is in [languages](languages.md).

### ÆVUM BASIC

`basic` enters a line-numbered BASIC with `DEF FN`, labels and routines, arrays and strings, graphics frames and sprites, the display Copper, music and break handling. Typing `FILE.BAS` runs a program. `/DEMO` holds `DEAL.BAS`, `FLIGHT.BAS`, `SQUARES.BAS` and `WALK.BAS`, and `SHIP.PX` for their sprites. STOP returns to the console and CONT reopens graphics without losing the claim. The language is [basic-v1](../../spec/lang/basic-v1.md), and its sources are in [system/basic](../../system/basic/).

### Logo

`/BIN/LOGO` is a Logo interpreter with an animated turtle on a 480 × 320 paper, a Book of illustrated examples with a manual and a word list, six challenges, an editor, a stepping debugger and a project gallery called My work ([logo-v1](../../spec/tools/logo-v1.md), language in [spec/lang/logo-v1.md](../../spec/lang/logo-v1.md)). From the console shell it runs full screen. In the GUI, the **Logo** object, `logo` in a shell or F10 `logo` opens it as a window. It works the same in both, and every screen can be used with the keyboard alone and shows its keys. Work saves automatically to `/WORK/LOGO`. Start with the [Logo guide](../guide/logo.md).

### MUSIC

`music` is a four-track piano roll ([music-v1](../../spec/tools/music-v1.md)). Each track plays one pitch at a time with a triangle, saw, pulse or noise wave. Bars have 16 sixteenth-note steps, and a loop lasts 1 to 4 bars. Scores are MUS1 files, `/WORK/TUNE.MUS` by default. `music -play FILE.MUS` plays one from the shell. Games play the same scores through LIBSND with `/DEMO/SCORE.H`.

### PIXEL

`pixel` is the sprite studio ([pixel-v1](../../spec/tools/pixel-v1.md)), a LIBGUI application. It edits 8, 16 or 32 pixel sprites with up to 8 frames and 3 layers, onion skin and 16 undo steps, in the theme's 16 colours, where index 0 is transparent. S saves a `.SPR` project and T exports the visible layers as game tiles (`.SPR.TIL`). It copies and pastes pixel rectangles through the clipboard in the `PXL8` format and as hex text. `sprplay /WORK/HERO.SPR` tries a sprite in a tiny game.

### CREATE

`create [NAME [c|hc|lisp]]` is the game studio ([create-v1](../../spec/tools/create-v1.md)). It runs on the desktop only and is built from LIBKIT widgets. The map, tiles and sprites it shows are [surfaces](../../spec/abi/libgui-v1.md#surfaces) that the desktop keeps in video memory; it loads one again when an import changes its art, and draws the art as pixels where the desktop has no room for it. Its window holds an icon toolbar, a project tree, tabbed documents (code, map, sprites, tiles, music), an Output pane with build diagnostics and a status line, and the desktop's menu bar shows CREATE's menus while it has the focus. A project lives in `/WORK/NAME` as one source file (`GAME.C`, `GAME.HC` or `GAME.LSP`) and `WORLD.DAT`, which holds a 20 × 15 tile map, 16 tiles, four sprite banks and a score.

F5 saves, builds with the guest `cc` and `ld` (or with `LISPCART` for Lisp) and runs the game on a private virtual console. The game borrows the screen through the raster handoff, and Q returns to the studio. A game defines `update()` and uses the small API in [cart.h](../../system/create/cart.h): `btn`, `tap`, `ticks`, `tile`, `put`, `count`, `spr`, `tone` and `banner`. A compiled game is `/WORK/NAME/PLAY`, and it runs outside the studio too.

## The object server

`/BIN/OBJSERV` holds the class registry: which classes of object there are, and where the code of each is. It is a program of its own, on the shell and desktop images alike, so a program without a desktop can ask it too. The kernel starts it beside the session, from `SERVICE=` in `/SYS/BOOT.CFG`, and restarts it when it ends ([boot](boot-and-kernel.md#bootcfg-and-the-session)). It draws nothing and prints only what is wrong with a class file, on console 1.

It reads `/SYS/CLASSES` at start and answers from memory on the port `objects.v1`. A rescan reads the folder on a second thread, and the old list answers until the new one is complete. Programs call it through [LIBOBJ](libraries.md#libobj), or post a watch request to be told of changes. The `classes` [command](#command-line-tools) is its command-line client. The desktop keeps a copy of the list ([registry.HC](../../system/gui/registry.HC)), which it asks for with posts and never waits for. It takes each new list, also from a server that was started again, and shows the first problem in the bar. `desktop` in the Run box has the folder read again. The server and its supervisor hold 160 KiB, and the desktop's first frame comes about 0.27 s later with it than without ([perf-log](../../archive/research/perf-log.md#object-server)). The full rules are in [objects-v1](../../spec/abi/objects-v1.md), and the on-machine page is [OBJSERV.TXT](../../system/help/OBJSERV.TXT).

## The GUI desktop

![What runs in a GUI session: the kernel, the GUI task, application tasks and the graphics device](../diagrams/desktop-session.svg)

`/BIN/GUI` is a session program, not part of the kernel. On V2 it is built from [gui_v2.HC](../../system/gui/gui_v2.HC). It owns the screen, the layout, focus, the palette and the clipboard. Every application is a separate task that asks it for windows through [LIBGUI](../../spec/abi/libgui-v1.md). The design aims at OS/2 Workplace Shell objects with the feel of SGI 4Dwm and the Amiga: things on the desktop are objects with classes and actions, and the toolkit draws a bevelled workstation look. See [GUI.TXT](../../system/help/GUI.TXT) for the keys.

### How a session runs

1. The kernel reads `SESSION=/BIN/GUI` and runs it at interactive priority as the home task of console input, restarting it if it ends ([kernel/session.c](../../kernel/session.c), [kernel/shell.c](../../kernel/shell.c)).
2. The GUI creates `/HOME/<user>/`, starts a rescue SHELL on console 2, opens a CORE graphics session with a 1024 × 768 raster, loads the theme and draws its chrome. Its own console, 1, holds one log line per event and receives the keyboard and pointer.
3. Each frame it drains console 1's events, routes them, serves requests on its ports, redraws only the damaged areas and presents.
4. **Console windows** are virtual consoles. With `TERM=ON` the GUI starts TERM, which runs the program, usually `/BIN/SHELL`, on its own console. Otherwise the GUI starts the program on a console of its own, puts keys into the focused console's queue and repaints rows whose change counter moved.
5. **LIBKIT windows draw with commands.** A LIBKIT client records each step as a draw list of clip, fill, style, text, copy, line, shape and surface commands, copies it into a 16 KiB shared buffer and sends it as a `GUI_DRAW` request. The GUI runs the list on the Graphics V2 GPU in every shown frame, tiled or floating: fills, lines, shapes and copies as GPU draw commands, images from [surfaces](../../spec/abi/libgui-v1.md#surfaces) it keeps in video memory, pixels through a staging ring, and text through the PP64 tile program. The window's only image is a texture in video memory ([windows without images](../../spec/abi/libgui-v1.md#windows-without-images)). A list for a hidden frame is dropped, and the GUI later sends the window an expose event so it redraws ([LIBKIT sends draw commands](../decisions.md#libkit-sends-draw-commands)).
6. **Pixel windows** belong to plain LIBGUI clients, and to a LIBKIT window whose first list the GUI refused. A client shares one buffer holding two images with the GUI, draws into the back image and sends *present*. The GUI posts input words to the client's `gui.input.NN` port. Ports and shared RAM are kernel services ([Message ports and shared memory](../decisions.md#message-ports-and-shared-memory)), and the protocol belongs to the GUI.
7. **Full-screen programs** such as AFTERGLOW, or a CREATE game, open graphics themselves. The GUI offers its raster once, the program claims it, and on exit or `GraphicsReturn` the GUI gets it back and repaints from RAM ([Graphics ownership and the raster handoff](../decisions.md#graphics-ownership-and-the-raster-handoff), [kernel-v14](../../spec/abi/kernel-v14.md)). V2 cannot hold or resume a borrower.

Ctrl+Alt+F1 shows the GUI's log, Ctrl+Alt+F2 the rescue SHELL, and Ctrl+Alt+F12 returns to the GUI. A hung GUI can always be escaped this way.

### Frames, windows and the desktop

The screen has 48 rows of 8 × 16 cells. Row 0 is the frame bar, or the menu bar on DESKTOP. On V2 the panes of a tiled frame reach the last row. DESKTOP keeps its last row for the taskbar, so its windows have a body of at most 1024 × 720.

- **Frames** are named layouts. `MAIN` starts with one SHELL pane and splits into tiles. `DESKTOP` holds up to twelve overlapping windows, and fewer large ones when their pictures fill the video memory ([V2 floating desktop](../../spec/abi/libgui-v1.md#v2-floating-desktop)). F9 toggles between DESKTOP and a tiled frame, F12 shows the next frame, F11 focuses the next pane and F10 opens the Run box. A session has 16 pane slots in all.
- **Windows** move by their title and resize by `[#]`. `[_]`, `[+]`, `[=]` and `[X]` minimise, maximise, restore and close. On V2 the whole window image follows the pointer, and a two-tone shadow falls to the right and below. Text windows keep 128 lines of scrollback.
- **The menu bar.** On DESKTOP in the workstation look (FRIENDLY), row 0 shows the menus of the focused window, which LIBKIT sends as a menu tree. A window without menus shows the desktop's own menu: Run... (F10), New Shell, New Frame, Close Pane, Arrange Windows, and Show for each other frame.
- **The top-right corner** is the System Settings corner, a gear at the right end of the menu bar. It lists every theme in `/SYS/THEMES`, then DESKTOP's windows, the focused one checked and minimised ones marked `-`, then **About AEVUM**, which shows the [About window](#about). Choosing a window raises and focuses it ([syscorner.HC](../../system/gui/syscorner.HC)).
- **Bar messages.** The desktop's own messages, such as `not found: NAME` or `could not start: /BIN/TERM`, show at the right of the top bar, before the gear, for five seconds. A program the desktop starts that ends without a window is always reported there ([starts.HC](../../system/gui/starts.HC)). While the Run box is open they show inside it. Only the GUI posts them. The first fault of the class files, such as `Bad class file NAME.CLS`, and `Object server not running` or `Object server not answering` wait until no other message shows and the Run box is closed.
- **The taskbar** is DESKTOP's last row: a MAIN button, a DESKTOP button, then one button per window. Clicking MAIN shows the MAIN frame. Clicking a window's button focuses it or brings it back from minimised, and minimises it if it already has the focus. FRIENDLY marks the active task in mint and minimised tasks in amber. The buttons narrow when more than six windows are open.
- **Desktop objects** are files in `/HOME/<user>/DESKTOP`. A `.OBJ` descriptor names an `ID`, a `CLASS` (`program`, `console`, `listener`, `folder`, `document`, `sprite` or `shadow`), a `NAME`, an `ICON` and a `TARGET`. A new desktop gets seven: Shell, Files, Pixel, Music, Create, Listener and Logo. Click opens an object. Right-click opens its menu ([object_menu.HC](../../system/gui/object_menu.HC)), whose **Properties...** opens the [Properties window](#properties). A shadow is a link to another object. A Lisp Listener can take over the open action for a class through the `desktop.v1` automation port ([V2 desktop objects](../../spec/abi/libgui-v1.md#v2-desktop-objects)).
- **The Run box** is the command line. F10, or Run... in the Desktop menu, opens it as a card in the middle of the screen; Return runs the line and Escape closes it ([runbox.HC](../../system/gui/runbox.HC)). It takes `split`, `close`, `files [FOLDER]`, `frame NAME`, `save NAME`, `forget NAME`, `pixels W H CMD`, `scene CMD`, `theme NAME`, `desktop`, `held` and `resume ID`. Any other name runs a saved command from `/HOME/<user>/COMMANDS.TXT`, then a program: a name with `/` is a path, and a bare name is tried in `/BIN`, `/DEMO` and `/HOME/<user>/BIN`. The program opens in a new pane, in TERM when `TERM=ON`. Tab completes, and history keeps 100 commands in `HISTORY.TXT`.

### Themes

A theme is a text file of `key=value` lines in `/SYS/THEMES`: a 16-colour palette, colour roles, a text map, border style, label case, title font, 8 × 8 icons, and the `role.NAME` indices that LIBKIT draws with. `WORK` is black and white. `FRIENDLY` uses a bright 16-colour palette, graphical buttons and icons, and marks the taskbar's active task in mint and minimised tasks in amber. `THEME=` in `BOOT.CFG` or `theme NAME` chooses one. A file that does not load falls back to WORK's built-in colours and logs the bad line. Clients read the first 16 palette entries, so a pixel window follows the theme.

### Writing a GUI program

Link `/SYS/LIB/LIBGUI.O` for a pixel window (`gui_open`, `gui_pixels`, `gui_present`, `gui_poll`, `gui_close`), a text pane running any program (`gui_console_open`), or the clipboard (`gui_clip_*`). Link `/SYS/LIB/LIBKIT.O` before it for resizable windows that draw with draw lists, widgets (stack, split, tabs, buttons, icon bars, scroll bars, trees, lists, text fields, dialogs, the file dialog) and menus. CREATE, TERM, ABOUT, PROPS and FILES use it, and `/SRC/KIT` is a small LIBKIT program to copy. `/DEMO/SWATCHES` and [examples/gui](../../examples/gui/) are short examples. The calls are listed in [libraries](libraries.md).

## Demos and examples

All of these are on both standard images. Type the name at a shell prompt, or `run NAME`. Q or Ctrl-C returns to the shell. [DEMOS.TXT](../../system/help/DEMOS.TXT) and `/DEMO/README.TXT` list them with their keys.

| Command | What it shows | Source |
| --- | --- | --- |
| `afterglow` | Nine scenes with a soundtrack, using PP64 programs | [examples/graphics/afterglow](../../examples/graphics/afterglow/) |
| `gravitas` | Gravity simulation computed on the PP64 pixel processor, with sound | [examples/graphics/gravitas](../../examples/graphics/gravitas/) |
| `liquid` | A skyline with a lens and gradient effects | [examples/graphics/liquid](../../examples/graphics/liquid/) |
| `lutlight` | A moving light on a trefoil, using LIBMATH | [examples/graphics/lutlight](../../examples/graphics/lutlight/) |
| `flux2`, `tunnel` | A rotating, zooming texture, and a flight through a polar texture tunnel | [examples/graphics/flux](../../examples/graphics/flux/) |
| `overtone` | An FM synthesizer on the programmable synth DSP, with six presets | [examples/sound/overtone](../../examples/sound/overtone/) |
| `rotor` | Night Rotor, an original theme for all twelve PCM voices and its own DSP patch | [examples/sound/rotor](../../examples/sound/rotor/) |
| `patchbay` | A modular synthesizer: route modules, draw a wave, apply the patch | [examples/sound/patchbay](../../examples/sound/patchbay/) |
| `copblit2`, `copblit` | Wireframe, Copper and filled-vector showcases | [system/graphics](../../system/graphics/) |
| `robolisp` | Robo-Soccer in native Lisp, with a live genetic tournament and music | [examples/lisp/robo-soccer](../../examples/lisp/robo-soccer/) |
| `robo2`, `duel` | Train Robo-Soccer players on V2, or watch two programs compete | [examples/lisp/robo-soccer](../../examples/lisp/robo-soccer/) |
| `robomaze` | Program a maze robot, with a field guide and a pilot manual | [examples/lisp/robo-maze](../../examples/lisp/robo-maze/) |
| `maze` | A Lisp menu: text maze evolution, a first-person 3D maze, Star Seeker | [examples/lisp](../../examples/lisp/) |
| `railball` | Three-on-three arena sports | [examples/railball](../../examples/railball/) |
| `copper`, `synth` | The Copper Steps MOD, and a 30-second synth piece | [system/sound](../../system/sound/) |
| `swatches`, `sprplay` | A LIBGUI palette window, and a sprite player for PIXEL projects | [examples/gui](../../examples/gui/) |
| `gfxdesk`, `gfxpanel` | A LIBSCENE2 scene with a turning emblem behind a window, and a LIBGFX panel | [examples/graphics/guest](../../examples/graphics/guest/) |
| `truecol` | The true-colour raster: gradients, panels and text | [system/diag/truecol.c](../../system/diag/truecol.c) |
| `losttest` | Loses the graphics device on purpose and checks that the program recovers | [system/diag/losttest.c](../../system/diag/losttest.c) |

The sound demos share one sound-device claim, which the kernel releases when the program exits, is killed or traps. `run copper &` plays in the background until `kill N`.

## Limits

| Limit | Value |
| --- | --- |
| Disks | Up to 10 volumes, each FAT v3 of at most 32 MiB |
| Tasks | 64 |
| Shell line, history | 512 characters, 32 commands |
| Pipeline | 8 programs |
| GUI panes, floating windows | 16 slots, 12 windows on DESKTOP |
| Desktop objects | 128 cached entries, 8 per page, paths up to 127 bytes |
| Pixel window | Width a multiple of 4 up to 1024, height up to 768; a resizable window's body up to 1024 × 736, or 1024 × 720 on DESKTOP |
| Clipboard | One item, up to 4 formats, 2 MiB in total |
| Text scrollback | 128 lines per console |

## Planned

These items are approved but not built.

- **Lisp as the shell.** The Lisp REPL is meant to become a system shell, SHELL and LISP in one prompt, rather than a separate language prompt. A HolyC32 REPL is planned in the same spirit. Today `/BIN/SHELL` and `/BIN/LISP` are separate programs.
- **A new file system.** FAT v3 is to be replaced by an ext2-like file system under its own specification.
- **More desktop classes.** The class registry, the files of `/SYS/CLASSES`, can be listed and searched, but nothing is made from it yet: `kit_create` still makes only the classes linked into the program, and the desktop's own objects do not use its copy of the list. Classes that the desktop serves from a module or another process are planned ([object server design](../object-server-design.md)).

## Where it lives

| What | Path |
| --- | --- |
| Help pages and disk tour | [system/help/](../../system/help/), [system/README.TXT](../../system/README.TXT), [system/BOOT.CFG](../../system/BOOT.CFG) |
| Shell, TERM | [system/shell/](../../system/shell/), [system/term/](../../system/term/) |
| Tools | [system/tools/](../../system/tools/), [system/tools/vi/](../../system/tools/vi/) |
| GUI session program, themes | [system/gui/](../../system/gui/), [system/themes/](../../system/themes/) |
| Object server, LIBOBJ | [system/objserv/](../../system/objserv/), [system/libobj/](../../system/libobj/) |
| LIBGUI, LIBKIT, draw lists | [system/libgui/](../../system/libgui/), [system/libkit/](../../system/libkit/), [system/drawlist/](../../system/drawlist/) |
| Applications | [system/create/](../../system/create/), [system/emacs/](../../system/emacs/), [system/music/](../../system/music/), [system/pixel/](../../system/pixel/), [system/logo/](../../system/logo/), [system/basic/](../../system/basic/) |
| Demos | [examples/](../../examples/), [system/graphics/](../../system/graphics/), [system/sound/](../../system/sound/) |
| Session start in the kernel | [kernel/session.c](../../kernel/session.c), [kernel/shell.c](../../kernel/shell.c), [kernel/console_switch.c](../../kernel/console_switch.c) |
| Specs | [spec/abi/libgui-v1.md](../../spec/abi/libgui-v1.md), [spec/abi/workspace-v1.md](../../spec/abi/workspace-v1.md), [spec/abi/kernel-v14.md](../../spec/abi/kernel-v14.md), [spec/tools/](../../spec/tools/), [spec/lang/](../../spec/lang/) |
| Image build | [Makefile](../../Makefile) (`build/system-v1.img`, `build/system-v2.img`), [make/gui.mk](../../make/gui.mk), [make/term.mk](../../make/term.mk), [make/volumes.mk](../../make/volumes.mk), [toolchain/disk/](../../toolchain/disk/) |
| Tests | [tests/integration/gui/](../../tests/integration/gui/), [tests/integration/kernel/shell.sh](../../tests/integration/kernel/shell.sh), [tests/integration/kernel/tools.sh](../../tests/integration/kernel/tools.sh), [tests/integration/shell_workbench.py](../../tests/integration/shell_workbench.py), [tests/integration/emacs_editing.py](../../tests/integration/emacs_editing.py) |
