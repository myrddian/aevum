<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Languages

ÆVUM 32 runs five languages. C and HolyC32 are compiled ahead of time by one compiler, `aevumcc`, into ELF objects that `ld` links into programs and the kernel loads. The kernel, the libraries, the shell, the tools and the three interpreters are all written in these two languages. Lisp, BASIC and Logo run inside programs built that way: Lisp compiles to native code while the program runs, and BASIC and Logo interpret their source. Hand-written native assembly and microcode exist too, but only for low-level work. This page explains what each language is for, shows a small example from the repository, says how to run it on the machine, and lists its limits. It ends with the build path that turns a source file into a running task.

![Sources pass through aevumcc to ELF objects, ld merges them with the C library and other libraries into a program file on the disk, and the kernel's TaskRun loads it as a task; make drives cc and ld by change stamps, the same tools run on the host and on the machine, and Lisp, BASIC and Logo run inside interpreter programs built the same way](../diagrams/build-pipeline.svg)

## At a glance

| Language | Source files | How it runs | Program | Spec |
| --- | --- | --- | --- | --- |
| C | `.c`, `.h` | Compiled by `aevumcc`, linked by `ld` | `/BIN/CC`, `/BIN/LD` | [c-builtins-v1](../../spec/lang/c-builtins-v1.md), [c-calling-v7](../../spec/abi/c-calling-v7.md) |
| HolyC32 | `.HC` | The same compiler and linker | `/BIN/CC`, `/BIN/LD` | [holyc32-v1](../../spec/lang/holyc32-v1.md) |
| Lisp | `.LSP` | Compiled to native modules at run time inside a Lisp world | `/BIN/LISP` | [lisp-v1](../../spec/lang/lisp-v1.md), [compiler-v1](../../spec/lisp/compiler-v1.md), [band-v1](../../spec/lisp/band-v1.md) |
| BASIC | `.BAS` | Interpreted | `/BIN/BASIC` | [basic-v1](../../spec/lang/basic-v1.md) |
| Logo | `.LGO` | Interpreted | `/BIN/LOGO` | [logo-v1](../../spec/lang/logo-v1.md), [tools/logo-v1](../../spec/tools/logo-v1.md) |
| Native assembly | `.s32` | Assembled on the host | `build/aevum-native` | [native-v7](../../spec/isa/native-v7.md) |

None of the languages has floating point. Where fractions are needed, Lisp uses signed 16.16 fixed point and Logo uses signed thousandths.

## C

C is the systems language. The kernel is C, and so are the C library, the device and GUI libraries, the Lisp core and the BASIC and Logo interpreters. See [Kernel in C, user environment above it](../decisions.md#kernel-in-c-user-environment-above-it).

`aevumcc` compiles a freestanding subset of C99. It refuses floating point, `long long` and other 64-bit integers, variable-length arrays, bit-fields, complex types, wide character literals, multi-character constants and old-style parameter lists, each with its own error. `char` and `_Bool` are 1 byte, `short` is 2, and `int`, `long`, enums and pointers are 4. The compiler is written in the same subset, reaches the host only through `compiler/sys.h` and compiles itself. See [One compiler for C and HolyC32](../decisions.md#one-compiler-for-c-and-holyc32).

### Builtins and tags

A kernel needs machine operations that C cannot say. `aevumcc` provides them as builtins with names C reserves, so C mode gains no new syntax. A builtin is recognised when its name is followed by `(` and no declaration of the same name is visible.

| Group | Examples | What they do |
| --- | --- | --- |
| Interrupts | `__builtin_ei`, `__builtin_di`, `__builtin_waitirq`, `__interrupt` | Enable, disable or wait for interrupts. `__interrupt` marks a handler that ends with `IRET` |
| Vectors and context | `__builtin_setivec`, `__builtin_settvec`, `__builtin_rdctx`, `__builtin_wrctx`, `__builtin_switch_context` | Install handlers, read and write CPU context registers, switch tasks |
| Blocks | `__builtin_movew`, `__builtin_fillb`, `__builtin_mover`, `__builtin_fillr` | The microcoded [block and rectangle operations](../hardware/cpu.md#block-and-rectangle-operations) |
| Checked MMIO | `__builtin_mmio_read32`, `__builtin_mmio_write32` | One device access that reports a refusal instead of trapping |
| Arithmetic | `__builtin_mulh`, `__builtin_mulq16` | The high word of a product, and a 16.16 product |
| Lisp assists | `__builtin_stackroom`, `__builtin_livepair` | Support for the Lisp runtime |

The full table, with argument types and the code each one produces, is in [c-builtins-v1](../../spec/lang/c-builtins-v1.md).

Three source tags tell the compiler which objects change behind its back. By default it keeps values it has loaded and reuses them ([Values are tracked by default](../decisions.md#values-are-tracked-by-default-owner)). An object written by an interrupt or another task must be `__shared` or `volatile`, and a hardware register must be `__device`. Tagged objects are read at every use, and `__device` accesses are never merged, dropped or reordered.

### Example

This is `/SRC/T/hello.c` from the system disk ([source](../../tests/integration/kernel/src-t/hello.c)). `aevum.h` and `string.h` come from `/SYS/INCLUDE`. `Greet` and `Twice` live in a HolyC32 file shown in the next section.

```c
#include <aevum.h>
#include <string.h>

#include "greet.h"

int main(int argc, char **argv)
{
    Greet(argv[0]);
    Print("twice %d, argc %d\n", Twice((int)strlen("abc")), argc);
    return 7;
}
```

`Print` is the console formatter that the kernel exports. It takes `%d %u %x %c %s %%` with a width and the `-` and `0` flags. A `main` with two parameters receives the arguments the shell passed, and its return value becomes the task's exit code.

### Running it

On the machine, compile each file, link, and run:

```text
/> cd /SRC/T
/SRC/T> cc hello.c
/SRC/T> cc -I INC util_with_long_name.HC
/SRC/T> ld -o HELLO hello.o util_with_long_name.o
/SRC/T> ./HELLO
```

`cc FILE` writes `FILE.o` with no runtime. `-I dir` adds a header directory searched before `/SYS/INCLUDE`, `-S` writes assembly, `-E` writes preprocessed text and `--check` only parses. `make` runs the same steps from a `MAKEFILE` (see [Building programs](#building-programs)). The on-machine help pages are [CC.TXT](../../system/help/CC.TXT), [LD.TXT](../../system/help/LD.TXT) and [MAKE.TXT](../../system/help/MAKE.TXT).

On the host the same compiler is `build/aevumcc` and the linker is `build/aevum-ld`. The host build uses them for every system program. See [toolchain.md](toolchain.md) for the host commands.

### How C maps to the machine

The CPU is a stack machine ([CPU and microcode](../hardware/cpu.md)). It has no general registers. Instead, it has a private file of 64 operand registers used as a stack, a return stack in RAM and a frame pointer. The compiler therefore produces stack code: operands are pushed, an operator such as `ADD` consumes the top two and pushes the result, and locals live either in the operand file or in frame slots reached with `LDL` and `STL`.

- **Calls.** Arguments are pushed in source order and `CALL` jumps. Under the v7 convention a callee sees only its own arguments. The caller saves any values it still needs before the call, either into frame slots or with `SAVE` and `RESTORE`. See [c-calling-v7](../../spec/abi/c-calling-v7.md).
- **Locals.** Up to 12 word-sized locals whose address is never taken stay in the operand file, where an access costs one clock instead of four or five ([Stack-resident locals](../decisions.md#stack-resident-locals)). `PICK`, `PUT` and `XCH` reach any depth in one clock ([stack exchange](../hardware/cpu.md#stack-exchange)).
- **Optimisation.** Eligible functions are lifted to SSA form and optimised before stack code is chosen ([SSA by default](../decisions.md#ssa-by-default)). A peephole pass then folds constants and shortens branches.
- **Encoding.** Instructions are packed two to a 32-bit word ([packed 8+8 encoding](../hardware/cpu.md#packed-88-encoding)). Native ISA v7 is the only target, and `--isa=7` is the default.

The optimisations that are on, those behind flags and the open candidates are listed in [compiler-optimisations.md](../compiler-optimisations.md).

### Limits

- No floating point, no 64-bit integers, no VLAs, no bit-fields.
- One ELF object per source file. On the machine `--compile-all` needs `-c`, so it can only write an object, never a bootable image.
- A program's code must fit below `00C00000`.
- A function exported to other programs has a name of at most 23 bytes.
- The C library is linked into each program, so a damaged heap ends only that program ([Pages only, and a libc in every program](../decisions.md#pages-only-and-a-libc-in-every-program)).

## HolyC32

HolyC32 is ÆVUM's own systems language, a HolyC-flavoured dialect that is C plus a few additions. The shell and most `/BIN` tools are HolyC32. A file whose name ends in `.HC` is HolyC32. Everything C accepts, HolyC32 accepts with the same meaning, except four changes listed below. One program may mix both dialects freely, because they share one set of external names.

### What it adds

| Feature | Example | Meaning |
| --- | --- | --- |
| Short type names | `U0 U8 I8 U16 I16 U32 I32 Bool` | `void`, `unsigned char`, `char`, ... `int`, `_Bool` |
| `class` | `class Point { I16 x; I16 y; };` | A synonym for `struct` |
| Print statement | `"%d * 7 = %d\n", n, n * 7;` | A statement that starts with a string calls `Print` |
| Default arguments | `I32 F(I32 a = 1, I32 b = 20);` then `F(, 9)` | Empty or missing positions take the default |
| Calls without parentheses | `GetChar` | A function that needs no arguments is called by name; `&F` is its address |
| Case ranges | `case 'a' ... 'z':` | One case per value |
| Top-level statements | `"HELLO\n";` at file scope | Run at program start, before `main` |
| Device declarations | `device U32 TEXT_MODE @ 0xF0056000;` | A `__device` object at a fixed address |
| Interrupt handlers | `interrupt U0 Tick() { ... }` and `SetInterruptHandler(Tick);` | A handler that ends with `IRET` |
| Inline native code | `asm { LIT 20; LIT 22; ADD }` | Native instructions emitted as written |
| Tagged words | `Fix`, `Unfix`, `Tag`, `Cons`, `Car`, `Cdr` | The native tagged-word and pair-heap opcodes |

The four changes to C meanings are: `()` means no parameters, `U8 *` and `char *` convert to each other, a bare function name is a call, and statements may appear at file scope. A C file that uses any HolyC32 construct gets one error that names HolyC32 and says what to write in C instead. See [holyc32-v1, C mode](../../spec/lang/holyc32-v1.md#c-mode).

### Example

The smallest HolyC32 program is one line, [tests/kernel/programs/hello.HC](../../tests/kernel/programs/hello.HC):

```c
"HELLO from HolyC32\n";
```

It needs no header and no `main`. The top-level statement is the program. A larger example is the helper file in `/SRC/T` ([source](../../tests/integration/kernel/src-t/util_with_long_name.HC)), which the C file above calls through ordinary C prototypes:

```c
#include "answer.h"

U0 Greet(U8 *name)
{
    "Hello from %s, linked on AEVUM\n", name;
}

I32 Twice(I32 x)
{
    return x * UTIL_FACTOR;
}
```

### Running it

HolyC32 uses the same `cc`, `ld` and `make` as C. `cc` picks the dialect from the `.HC` suffix. `-HC` forces HolyC32 and `-std=c` forces C. Headers included from a `.HC` file are read as HolyC32. The runtime in `compiler/runtime/` is always C.

### Limits

HolyC32 has C's limits. In addition, an `asm` block has no labels, may name only global objects and functions, and must leave the data stack as it found it. A case range may cover at most 4,096 values. An interrupt handler cannot be called directly. The pair heap that `Cons` uses is never reclaimed.

## Building programs

A program on ÆVUM 32 is a relocatable ELF object on the disk. The kernel links it when it runs, so a program never contains absolute addresses. See [Programs are ELF objects linked by the kernel](../decisions.md#programs-are-elf-objects-linked-by-the-kernel) and [elf-v1](../../spec/abi/elf-v1.md).

### Step by step

1. **Compile.** `aevumcc FILE` preprocesses, parses and compiles one source file into one ELF32 relocatable object, with `e_machine` `0xC032` and one relocation type, `R_AEVUM_32`. Calls to functions in other files, the C library or the kernel stay undefined symbols. A file that defines `main` or has HolyC32 top-level statements becomes a **program object**, whose `__cc_entry` is at offset 0 of `.text`. Any other file is a **library object**.
2. **Link.** `ld -o OUT OBJ...` merges exactly one program object with any number of library objects, then appends the C library, `/SYS/LIB/LIBC.O` on the machine. It resolves globals between the inputs. Names no input defines, such as `Print` or `TaskRun`, stay undefined as kernel imports. The output is still a relocatable object, and `ld` can link it again. `ld --library` merges library objects into one library object instead. That is how the C library and the other `/SYS/LIB` libraries are built.
3. **Store.** The program is an ordinary file on the [FAT disk](../hardware/devices.md#fat-v3). System programs live in `/BIN`, demos in `/DEMO`.
4. **Load.** The shell, `make` or the GUI calls the kernel's `TaskRun` family. The kernel reads the file, checks every header, section, symbol and relocation, and makes a new protected process. It places `.text`, `.data` and `.bss` at virtual address `00010000`, points each undefined symbol at the slot of the kernel export of that name, applies the relocations, and starts a task in user mode at `__cc_entry`. Pages of the image are filled when they are first touched ([boot-and-kernel.md](boot-and-kernel.md#loading-and-running-programs)). The entry calls `__cc_libc_init` to set up the heap, runs any HolyC32 top-level statements, then calls `main`. Its return value is the task's exit code. See [kernel-api.md](kernel-api.md) for the call itself.

Libraries are linked statically: `ld` copies the library object into the program. The device and GUI libraries in `/SYS/LIB` (for example `LIBGUI.O`, `LIBGFX.O`, `LIBSND.O`) are named on the `ld` command line. Two graphics libraries share one API, and the program chooses between them at link time ([Libraries chosen at link time](../decisions.md#libraries-chosen-at-link-time-owner)). [libraries.md](libraries.md) lists them.

A program may ask for a starting heap by defining `unsigned int __cc_heap_pages = N;` in 4 KiB pages. The heap grows past that as the program allocates. `/BIN/CC` and `/BIN/LD` ask for 64 pages and `/BIN/MAKE` for 32.

A linked program exports nothing by default. `ld --export NAME` keeps a function global, and the loader then publishes it in the system symbol table for other programs to call.

### make

`make` rebuilds targets from a `MAKEFILE`. The same source builds `build/aevum-make` for the host and `/BIN/MAKE` for the machine. See [make-v1](../../spec/tools/make-v1.md) and [One object per file, with ld and make on the machine](../decisions.md#one-object-per-file-with-ld-and-make-on-the-machine).

This is `/SRC/T/MAKEFILE` ([source](../../tests/integration/kernel/src-t/MAKEFILE)), trimmed to its main rules:

```make
OBJS = hello.o util_with_long_name.o

HELLO: $(OBJS)
	LD -o HELLO $(OBJS)
hello.o: hello.c greet.h
	CC hello.c
util_with_long_name.o: util_with_long_name.HC INC/answer.h
	CC -I INC util_with_long_name.HC
```

- **When it rebuilds.** A target is out of date when its file is missing, when a dependency's change stamp is greater than the target's, or when a dependency was rebuilt in this run. On the machine a change stamp is not a time: the file system keeps a counter that every write raises and stores it in the directory entry ([fat-v3](../../spec/disk/fat-v3.md)). On the host the stamp is the file's modification time.
- **How it runs commands.** A command is a program and its arguments. There is no shell, quoting, redirection or pattern rule. On the machine a bare name is looked up in `/BIN`, then `/DEMO`, and run with `TaskRunWith`. `make` waits for each command and stops at the first nonzero exit.
- **Limits.** 64 variables, 256 rules, 256 targets, 128 dependencies per rule, 32 commands per rule, 1,024 bytes per line before expansion and 4,096 after.

`make` runs one command at a time and waits for it, so a build never has `cc` and `ld` competing for the page pool.

## Lisp

Lisp is the live, interactive language. A person or an agent can redefine a function in a running session, and an error lands in a debugger instead of ending the task. The dialect is a subset of Common Lisp. The editor `EMACS` is written in it, and programs reach graphics and sound through the device libraries ([Device access from Lisp](../decisions.md#device-access-from-lisp), [lisp-devices-v1](../../spec/abi/lisp-devices-v1.md)).

### The world

`/BIN/LISP` is a C program built through the pipeline above. Each copy runs one **world**: a heap of Lisp objects with logical processes, a precise, non-moving, incremental collector, and conditions and restarts that act before hardware faults would. See [The Lisp world](../decisions.md#the-lisp-world).

- **Compiler.** The Lisp compiler is written in Lisp (`system/lisp/compiler/`). It turns forms into native v7 code in a **C32M module**. Every `DEFUN` is compiled before it is published, so defined functions run as native code. A small C interpreter in the core starts the compiler from its seed source on a cold build, and `lisp --seed` selects it directly. The system disk carries the compiler already compiled (`/LISP/COMP.B2`, `/LISP/PRE.B2`, `/LISP/COND.B2`), built on the host by `build/aevum-lispcache`, so a normal start does no cold build.
- **Bands.** `:save NAME` writes the whole quiescent world, compiled code included, to a **band** file. Two slots, `/SYS/LISP/WORLD.A` and `/SYS/LISP/WORLD.B`, alternate, so a failed save keeps the previous world. The next start loads the newer valid band and calls `NAME` without recompiling anything. See [band-v1](../../spec/lisp/band-v1.md).
- **Programs.** `FILE.LSP` compiles the file into a native module in a fresh world and runs its top-level forms. The module is cached in `/LISP/RUN` and reused until the source or the toolchain changes.

### Example

From [examples/lisp/maze-gp.lsp](../../examples/lisp/maze-gp.lsp):

```lisp
(defun mz-min (a b)
  (if (< a b) a b))

(defun mz-distance (a b)
  (let ((w *mz-width*))
    (+ (mz-abs (- (mod a w) (mod b w)))
       (mz-abs (- (truncate a w) (truncate b w))))))
```

Device calls look like `(device-call :gfx-fill 24 176 176 64 20)`, from [examples/lisp/avdemo.lsp](../../examples/lisp/avdemo.lsp).

### Running it

| Command | What it does |
| --- | --- |
| `lisp` | Start the REPL, or a saved world if there is one |
| `FILE.LSP ARG...` or `lisp FILE.LSP ARG...` | Compile and run a program; `*ARGV*` holds the path and the arguments |
| `lisp --batch FILE [REPORT]` | Evaluate a file of up to 64 KiB with no debugger, exit 0 or 1, and optionally write a JSON report |
| `:load FILE` | Evaluate a source file in the current world |
| `:describe NAME`, `:find-definition NAME` | Show a symbol's kind, arguments and documentation, or where its source is |
| `:save NAME`, `:quit` | Save a band with entry `NAME`, or return to the shell |

On the desktop the **Listener** object opens `/BIN/LISP --desktop`, which loads `/LISP/DESKTOP.LSP`. Its forms find and open desktop objects and show their properties, and a `defmethod` on `desktop-open` changes what a click does while the desktop runs. The text REPL, the debugger and the MCP (Model Context Protocol) server all drive the same world. On-machine help: [LISP.TXT](../../system/help/LISP.TXT).

### EMACS

`/BIN/EMACS` is a small C launcher ([system/emacs/launch.c](../../system/emacs/launch.c)) around an editor written in Lisp (`system/emacs/*.lsp`). The launcher starts a world, loads the compiled compiler libraries and the prebuilt module `/LISP/EMACS.C32M`, then calls `(emacs FILE)`. The keys follow Emacs: `C-x C-f`, `C-x C-s`, incremental search, a kill ring and undo. `Esc :` evaluates one Lisp form. A file can hold up to 24,576 characters. See [EMACS.TXT](../../system/help/EMACS.TXT).

### Limits

- Fixnums run from −536,870,912 to 536,870,911. There are no bignums, ratios or floats. Signed 16.16 fixed-point objects cover fractions.
- One user package plus a keyword namespace.
- `DEFMETHOD` dispatches only on the exact structure type of the first argument, with one fallback.
- The reader supports a fixed set of dispatch forms: `#x`, `#(`, `#\` and `#'`.
- A band holds a resource's description, not a live handle, so devices are reopened after a load.

## BASIC

ÆVUM BASIC is the beginner's language: numbered lines, an immediate prompt and simple graphics and sound. `/BIN/BASIC` is a C interpreter ([system/basic](../../system/basic/)) that runs on the caller's console. See [basic-v1](../../spec/lang/basic-v1.md).

### Example

[examples/basic/SQUARES.BAS](../../examples/basic/SQUARES.BAS):

```basic
10 REM The first N odd numbers add up to N squared.
20 LET S = 0
30 FOR N = 1 TO 5
40 S = S + 2*N - 1
50 PRINT N; " squared is "; S
60 NEXT N
70 END
```

Beyond line numbers it has labels (`@loop`), `WHILE`, `REPEAT`, `DEF FN`, and procedures with `DEF PROC`, `LOCAL` and `ENDPROC`, which recurse. [WALK.BAS](../../examples/basic/WALK.BAS) uses them to solve a maze. On V2 the media statements open a screen, load sprites, play sounds and read keys: see [FLIGHT.BAS](../../examples/basic/FLIGHT.BAS).

### Running it

Type `basic` for the `BASIC>` prompt, or `FILE.BAS` at the shell to run a listing once and return. At the prompt, `LIST`, `RUN`, `CONT`, `RENUM`, `NEW`, `SAVE "file"`, `LOAD "file"` and `QUIT` work as on a home computer. Esc or `STOP` pauses and `CONT` resumes. The demos are in `/DEMO`. On-machine help: [BASIC.TXT](../../system/help/BASIC.TXT).

### Limits

| Resource | Limit |
| --- | --- |
| Program | 256 lines, numbered 1 to 65,535, each with up to 160 characters of statements |
| Numbers | Signed 32-bit integers that wrap; division truncates toward zero |
| Names and values | 128 names, 512 values; one value per scalar or array element |
| Strings | Up to 166 ASCII characters |
| Nesting | 16 active parenthesis pairs, subscripts and function arguments together |
| File | 43,008 bytes for `LOAD` |

## Logo

Logo teaches programming with a turtle. `/BIN/LOGO` is a C program ([system/logo](../../system/logo/)) that holds the interpreter, an animated turtle on 480 × 320 paper, an editor, a step-through debugger, a book of illustrated examples, a manual, six challenges and a gallery of saved work. See [logo-v1](../../spec/lang/logo-v1.md) for the language, [tools/logo-v1](../../spec/tools/logo-v1.md) for the workspace and the [Logo guide](../guide/logo.md) for a first start.

### Example

From the lessons in [system/logo/lessons.c](../../system/logo/lessons.c):

```logo
TO SQUARE :SIDE
  REPEAT 4 [FD :SIDE RT 90]
END
TO FLOWER :N :SIDE
  REPEAT :N [SQUARE :SIDE RT 360 / :N]
END
SETPC 3
FLOWER 12 60
```

It has words and lists, `MAKE` and `LOCALMAKE`, `TO` ... `END` procedures with `OUTPUT` and `STOP`, `MAP`, `FILTER`, `REDUCE`, `RUN`, and music with `NOTE` and `PLAY`.

### Running it

Type `LOGO` at the shell for full screen, or open the **Logo** object on the desktop (or press F10 and type `logo`) for a window. F1 to F8 open the book, editor, inspector, history, run, step, stop and speed controls. Work saves itself to `/WORK/LOGO` as `.LGO` programs and `.PIC` pictures. On-machine help: [LOGO.TXT](../../system/help/LOGO.TXT).

### Limits

Numbers are signed thousandths up to ±2,147,483.647. Angles are in degrees. A workspace holds 96 procedures, 256 active calls, 640 bindings and 20,000 value cells. A token or prompt line is at most 511 bytes. The full table is in [logo-v1, resource limits](../../spec/lang/logo-v1.md#resource-limits).

## Assembly and microcode

Two lower layers exist for work the compiler cannot do.

- **Native assembly** (`.s32`) is assembled on the host by `build/aevum-native` into native v7 code. [examples/console.s32](../../examples/console.s32) is a complete console echo loop in it. Inside a program, HolyC32 `asm { }` blocks are the usual way to write a few native instructions.
- **Microcode** (`.uasm`) defines the native instruction set itself. The host microassembler `build/aevum-microasm` builds it. See [CPU and microcode](../hardware/cpu.md).

Neither tool runs on the machine. See [toolchain.md](toolchain.md).

## Planned

These are directions the owner has set. None of them is built yet.

- **Lisp as the system shell.** The Lisp REPL is meant to become the system shell, one prompt that is both SHELL and Lisp, rather than a separate language prompt. Today SHELL is a HolyC32 program and Lisp starts from it.
- **A HolyC32 REPL** in the same spirit, evaluating HolyC32 statements interactively.

## Where it lives

| What | Path |
| --- | --- |
| Language specs | `spec/lang/c-builtins-v1.md`, `spec/lang/holyc32-v1.md`, `spec/lang/lisp-v1.md`, `spec/lang/basic-v1.md`, `spec/lang/logo-v1.md` |
| Calling convention and objects | `spec/abi/c-calling-v7.md`, `spec/abi/elf-v1.md` |
| Lisp compiler and bands | `spec/lisp/compiler-v1.md`, `spec/lisp/band-v1.md`, `spec/abi/packed-native-v6.md` |
| Tools specs | `spec/tools/make-v1.md`, `spec/tools/logo-v1.md` |
| Compiler (`aevumcc`, `/BIN/CC`) | `compiler/` |
| C runtime and headers | `compiler/runtime/`, `compiler/runtime/include/` |
| Linker and make | `tools/ld/`, `tools/make/` |
| Kernel loader | `kernel/load.c`, `kernel/elf.c`, `kernel/reloc.c` |
| Lisp core, compiler and seed | `system/lisp/`, `system/lisp/compiler/`, `system/lisp/seed/` |
| Lisp host cache builder | `tools/lispcache/` |
| EMACS | `system/emacs/` |
| BASIC | `system/basic/`, `examples/basic/` |
| Logo | `system/logo/` |
| Shell and tools in HolyC32 | `system/shell/`, `system/tools/` |
| On-machine help | `system/help/` |
| Compile-link-run sources (`/SRC/T`) | `tests/integration/kernel/src-t/` |
| Tests | `tests/compiler/`, `tests/ld/`, `tests/make/`, `tests/logo/`, `tests/integration/kernel/cc_ld.sh`, `tests/integration/kernel/make.sh`, `tests/integration/kernel/basic.sh`, `tests/integration/lisp.sh`, `tests/integration/selfhost.sh` |
