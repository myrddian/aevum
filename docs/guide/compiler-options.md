<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Compiler options

Every `cons32cc` option, and the runtime and console each program gets. [Languages](../software/languages.md) describes the dialects.

`cons32cc` compiles C and HolyC32 to packed C32N v7 images and relocatable ELF objects. `make` builds it as `build/cons32cc` with the host C compiler. Its own source is written in the subset it accepts, and `make compiler-selfcheck` (part of `make test`) proves it: `build/cons32cc` compiles every compiler source except `sys_host.c`, plus the stub portability layer `compiler/sys_stub.c`, into `build/cons32cc-self.c32n`. The monitor runs that image, which loads, starts and calls `main`. `main` reaches its first host request and the stub's `abort` halts with TOS `DEADBEEF`.

```text
cons32cc [-HC | -std=c] [-c] [-S | -E] [--check] [--isa=7] [-nostart] [-I dir]... [-o out] file
cons32cc --compile-all [-HC | -std=c] [-c | -S | -E] [--check] [--isa=7] [-nostart] [-I dir]... [-o out] file...
```

| Option | Effect |
| --- | --- |
| `-HC`, `-std=c` | Compile every input as HolyC32 or as C. Without either, `.HC` files are HolyC32 and other files C |
| *(default)* | One file in, one [ELF32 relocatable object](../../spec/abi/elf-v1.md) out, named from the file's stem plus `.o` in the working directory, without the runtime. More than one input is an error without `--compile-all`. A `-o` ending in `.c32n` draws a warning |
| `--compile-all` | Compile all the inputs as one program with the runtime and write a C32N image. This is the whole-program mode the kernel, the self-compile and the examples use. The image needs it even for one file |
| `-c` | Accepted and ignored per file, even with `-S` or `-E`. With `--compile-all`, write an ELF object of all the inputs instead of an image, without the runtime. A program object (one with `main` or top-level statements) has the entry `__cc_entry`, and a library object has none. Runtime calls stay undefined for the loader |
| `-E` | Write the preprocessed text |
| `-S` | Write native assembly, which `cons32-native asm` turns into the same image |
| `--check` | Parse and check only, writing nothing |
| `--isa=7` | Select packed [native ISA v7](../../spec/isa/native-v7.md), the only target |
| `-nostart` | Leave the runtime's `start.c` out. The program defines `_start`, and may define `abort`, `exit` and `abs`. In an object, the file that defines `_start` is the program object, and its `__cc_entry` is `CALL _start; HALT` |
| `-I dir` | Add an include directory, searched before the runtime headers |
| `--ssa`, `--no-ssa` | SSA is the default for host and guest C and HolyC32. Use `--no-ssa` for one translation or `make CONS32CC_SSA=0` for a whole-system opt-out. [Compiler default](../../archive/adr/0037-default-ssa.md) |
| `--frames` | Keep a frame pointer in every emitted function for backtraces. [Stack-resident locals](../../spec/abi/c-calling-v1.md#stack-resident-locals) |
| `--frameless-leaves` | Allow eligible private leaves in `--compile-all` native images to omit their physical frames. [Frame rules](../../spec/abi/c-calling-v1.md#private-frameless-leaves) |
| `--auto-inline`, `--no-auto-inline` | Select, or do not select, direct calls to visible definitions by body size, use count and loop weight. [Inlining policy](../../spec/abi/c-calling-v1.md#direct-call-inlining) |
| `--inline-static-leaves` | Inline eligible private integer calls in `--compile-all` native images. [Inlining rules](../../spec/abi/c-calling-v1.md#inlined-private-calls) |
| `--verify-loop-stacks` | Report loop stack proofs and candidate locals to stderr for `--compile-all` native code generation. Adds diagnostics without changing output. |
| `--no-stack-locals` | Keep every local in its frame slot. By default word locals that are only read and written live on the data stack, reached with `PICK` and `PUT`. [Stack-resident locals](../../spec/abi/c-calling-v1.md#stack-resident-locals) |
| `--cache-loop-locals` | Keep one initialized integer local on the stack in eligible private loops in `--compile-all` native images. [Loop cache rules](../../spec/abi/c-calling-v1.md#cached-loop-locals) |
| `--no-load-reuse` | Load every value and form every address again instead of reusing it |
| `--no-ssa-guard` | Skip the per-function comparison of SSA with normal code |
| `--ssa-naive`, `--ssa-dump`, `--ssa-report` | Compiler debugging: lower SSA to frame slots, print each function's SSA form, or print why a function stays off the SSA path |
| `-o out` | Name the output. The default is the stem plus `.o` per file, `a.c32n` with `--compile-all`, `a.s32` with `-S` and `a.o` with `--compile-all -c` |

With `--compile-all` the files given form one program, and one program may mix both dialects. Diagnostics are `file:line:col: error: message` on standard error, up to 20 before the compiler stops, and the exit status is 0 on success and 1 on any error.

- **C mode** accepts a freestanding C99 subset with a full preprocessor: no floating point, no `long long`, no VLAs and no compiler extensions. `char` is signed and 1 byte, `short` 2 bytes, and `int`, `long`, pointers and `size_t` 4 bytes. A C file never accepts HolyC32 syntax, and each HolyC32 construct used there gets a message that names it.
- **Kernel builtins** give C the machine operations a kernel needs without new syntax: `__builtin_ei`, `__builtin_di`, `__builtin_setivec`, `__builtin_settvec`, `__builtin_switch_context` and the `__interrupt` function specifier. [C builtins v1](../../spec/lang/c-builtins-v1.md) pins each one, including the exact task-switch sequence.
- **HolyC32** adds built-in type names such as `U8` and `I32`, `class`, print statements, default arguments, case ranges, calls without parentheses, top-level statements, devices at fixed addresses, interrupt handlers, inline `asm { … }` blocks and tagged-word intrinsics. The [HolyC32 language v1](../../spec/lang/holyc32-v1.md) pins each one.
- **Calls, frames and memory** follow the [C calling convention v7](../../spec/abi/c-calling-v7.md). In a standalone image code and data load at address 0, then BSS and the heap. The data stack takes the second MiB from the top of RAM and the return stack, which holds the frames, takes the top MiB.

**The runtime** in `compiler/runtime` is compiled as C into every program. Startup clears BSS, sets up the heap, runs every file's top-level statements in command-line order and then calls `main` if it is defined. The program halts with main's return value, or 0 without a `main`, as TOS. The headers are `stdint.h`, `stddef.h`, `stdbool.h`, `stdarg.h`, `limits.h`, `string.h` (`memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strcmp`, `strncmp`, `strchr`), `stdlib.h` (`malloc`, `calloc`, `realloc`, `free`, `abort`, `exit`, `abs`) and the platform header `cons32.h`. `abort` halts with TOS `DEADBEEF` and `exit` with its status.

**The console.** `cons32.h` declares every device register as a volatile pointer, and the text console on the 80 × 30 text plane. Startup selects text mode and clears the screen. `Print` writes formatted text there with `%d %u %x %c %s %%`, an optional `-` or `0` flag and a field width. The console handles `\n`, `\r`, `\t` and `\b` and scrolls past the last row.

A C program, [hello.c](../../tests/compiler/programs/hello.c), prints one line and returns 0:

```c
#include <cons32.h>

int main(void)
{
    Print("Hello, CONS-32!");
    return 0;
}
```

A HolyC32 program, [print_statement.HC](../../tests/compiler/programs/print_statement.HC), prints with bare string statements and returns 7. It needs no header:

```c
I32 main()
{
    I32 n = 6;

    "Hello, HolyC32!\n";
    "%d * %d = %d\n", n, 7, n * 7;
    "%s-%c %u\n", "abc", 'x', 255;
    "do" "ne\n";
    return 7;
}
```

Compile and run it with the following commands. `--max-clocks N` runs a native image without a trace until it halts or faults. It fails with "Clock budget exhausted" when N clocks pass first. `--text FILE` writes the screen.

```sh
build/cons32cc --compile-all tests/compiler/programs/print_statement.HC -o build/print.c32n
build/cons32-monitor --native build/print.c32n --max-clocks 50000000 --text build/print.txt
```

The monitor reports `Halted` with `TOS=00000007`, and the first four lines of `build/print.txt` are `Hello, HolyC32!`, `6 * 7 = 42`, `abc-x 255` and `done`. The [compiler tests](../../tests/compiler/run.sh) compile and run every program under `tests/compiler/programs` this way and check diagnostics, `--check` and `-E` output.
