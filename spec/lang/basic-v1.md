<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS BASIC v1

This covers Phases 1 to 3 of the [CONS BASIC design](../../docs/superpowers/specs/2026-12-13-cons-basic-design.md).

`basic` starts an interactive interpreter on the caller's console. `basic FILE` loads
and runs a listing once, returning 0 on success or 1 on error. The shell also accepts
a path ending in `.BAS` directly. Both the extension and BASIC keywords ignore case.

## Editing

Enter a number from 1 to 65535 followed by one or more statements to insert or replace a
program line. Enter the number alone to remove it. Lines run in numerical order.
The interpreter holds up to 256 lines, each with up to 160 ASCII characters of
statement text. Console input accepts up to 166 characters including the number.

| Command | Effect |
| --- | --- |
| `LIST` | Print the numbered source. |
| `RUN` | Clear variables, arrays and the control stack, reset DATA and the random generator and start at the lowest line. |
| `CONT` | Continue after STOP or a keyboard break, preserving the current values, DATA position, generator and control stack. |
| `RENUM [first[,step]]` | Renumber the whole program. Both arguments default to 10 and must be positive line numbers. |
| `NEW` | Clear the program and variables. |
| `SAVE "file"` | Write or replace a plain text listing with LF line endings. |
| `LOAD "file"` | Replace the program and clear variables on successful import. |
| `HELP` | Show an example and the commands. |
| `QUIT` or `BYE` | Exit to the shell. |

Paths may omit quotes if they contain no spaces. LOAD accepts LF, CRLF or CR
and a final line without a terminator. It ignores blank lines and applies numbered
edits in file order. The file limit is 43,008 bytes. A failed import preserves the
previous listing. RUN indexes labels and routine definitions before execution.
Other statements are parsed as execution reaches them. A runtime error reports
the BASIC line number. Global variables remain available at the prompt after a run.

Use a colon between statements on a numbered line or between immediate statements.
A colon in a quoted string is literal. REM and an apostrophe at the start of a
statement consume the rest of the line. Editor commands such as LIST occupy their own line.

Esc interrupts before the next statement. Esc during INPUT retries that statement
when resumed. STOP pauses immediately after itself, even midway through a line.
Enter immediate statements to inspect or change values before CONT. A runtime error
or END ends execution. A program launched from the shell returns to the shell on
STOP or interruption. A keyboard break exits with status 1, STOP with status 0.

Editing, successful RENUM, NEW and successful LOAD cancel CONT and rewind DATA.
RENUM updates literal targets of GOTO, GOSUB, THEN and RESTORE, leaving comments,
strings, labels and other numbers intact. A missing numeric destination, oversized
line or line number overflow rejects the entire rewrite.

## Names, arrays and strings

Names begin with an ASCII letter and contain up to 31 letters, digits and underscores.
Case is ignored. A final `$` selects a separate string name. Use names other than
keywords to avoid ambiguity. Unassigned scalars start at zero or the empty string.
The interpreter holds 128 names and 512 values. Each scalar or array element uses
one value. NEW, LOAD and RUN clear the definitions.

`DIM points(9)` creates ten integer elements indexed 0 through 9.
`DIM names$(3)` creates four strings. Declare one array per DIM. The upper bound
is an inclusive integer expression evaluated once. Reusing a name of the same
type, omitting an array index or accessing an index outside the bounds is an error.

String values hold up to 166 ASCII characters. Double a quote inside a literal to
include it. Join strings with `+`. Use `=` and `<>` in IF for case-sensitive string
comparisons. INPUT into a string stores the line as typed, without the Enter key.

## Expressions and statements

Use signed 32-bit decimal integers. Arithmetic groups, subscripts and built-in function arguments
share a limit of 16 active nested pairs across function calls. Unary signs bind
first, then `*`, `/` and `MOD` (also `%`), then `+` and `-`. Operators of the same
precedence associate to the left. Division truncates toward zero. Division or
remainder by zero stops execution. Arithmetic wraps at 32 bits. An optional final
comparison with `=`, `<>`, `<`, `<=`, `>` or `>=` produces 1 for true and 0 for false.

These statements work both at the prompt and in a program.

| Statement | Effect |
| --- | --- |
| `LET A = expression` | Set a variable or array element of the same type. The word LET is optional. |
| `INPUT A` | Prompt with `?` and evaluate one numeric expression into A. Use `INPUT A$` for text. |
| `PRINT "Sum = "; A+B` | Print double-quoted text or expressions. A comma inserts one space. A semicolon joins items. A trailing separator suppresses the newline. `?` abbreviates PRINT. |
| `IF expression THEN statement` | Execute the statement if true. A false condition skips the rest of this physical line. Place nested IF and loop boundaries on separate statements outside the conditional. |
| `REM text` | Ignore the rest of the line. An apostrophe also starts a comment at the beginning of a statement. |

Numbered programs also support these control statements.

| Statement | Effect |
| --- | --- |
| `GOTO 40` | Jump to line 40. `IF A THEN 40` abbreviates `IF A THEN GOTO 40`. |
| `GOSUB 100` and `RETURN` | Call a subroutine and return to the following line. |
| `FOR I = 1 TO 10 STEP 2` and `NEXT I` | Evaluate bounds and step once. The default step is 1. Negative steps count down. A zero step is an error. Both bounds are inclusive. A range starting beyond the limit skips to the matching NEXT. The variable after NEXT is optional. |
| `WHILE n>0` and `WEND` | Test before each iteration. A false first test skips the entire loop. ENDWHILE also closes the loop. |
| `REPEAT` and `UNTIL n=0` | Execute the body at least once and repeat while the closing test is false. |
| `STOP` | Pause the run. Use CONT at the prompt to resume. |
| `END` | Finish the run. Reaching the end of the listing also finishes it. |

Loops, GOSUB, PROC and FN share 32 stack entries. Loop endings and a bare RETURN
must match the top entry. GOTO leaves the stack unchanged.

## Labels and routines

Start a numbered line with `@name` to label it. Put a colon before any following
statement. Use a label wherever a literal line number is accepted by GOTO, GOSUB,
THEN or RESTORE. Forward references work. RENUM preserves label spelling.

```basic
10 GOSUB @greeting
20 END
30 @greeting: PRINT "Hello": RETURN
```

Write DEF PROC and DEF FN headers and their ENDPROC and ENDFN terminators on
lines of their own. Definitions may precede or follow calls. Ordinary sequential
execution skips the definitions. Definitions cannot nest. Labels, procedures and
functions each have their own case-insensitive names and share a limit of 64 entries.
Use plain identifiers without a suffix for these names. Leave a space between
PROC or FN and the name.

```basic
10 DEF FN square(n)=n*n
20 DEF PROC show(title$,n)
30 LOCAL result
40 result=FN square(n)
50 PRINT title$;result
60 ENDPROC
70 PROC show("Square of seven = ",7)
```

Arguments are evaluated left to right in the caller and passed by value.
Use up to eight integer or string parameters. Empty parentheses are optional
for zero parameters. Each call creates fresh parameters. LOCAL declares one
or more comma-separated scalars initialized to zero or the empty string.
They use the same storage limits as globals. Lookup chooses the most recent
active binding, then a global. A name assigned without a binding creates a global.
DIM creates global arrays. A duplicate local or parameter in one call is an error.

ENDPROC returns to the next statement in the caller. Use `IF done THEN ENDPROC`
to return early. The prompt also accepts PROC calls while no program is paused.
STOP preserves active procedure locals for inspection and editing until CONT.
Returning releases the call's bindings. An error, END or cancelling CONT by
editing the listing discards all suspended calls and their locals.

FN returns an integer. Use a single expression as above or a block that returns
with `= expression` or `RETURN expression`. Reaching ENDFN without a value is an error.
An early routine exit drops its unfinished loops. A function runs synchronously
inside its calling expression. Up to ten FN calls may be active. STOP inside FN
is an error. Esc during a function cancels the active expression. CONT retries
the outer statement, so any earlier effects of that statement may occur again.

```basic
10 DEF FN fact(n)
20 IF n<=1 THEN =1
30 =n*FN fact(n-1)
40 ENDFN
50 PRINT FN fact(6)
```

This prints 720. The [maze solver](../../examples/basic/WALK.BAS) demonstrates
recursive procedure calls, separate coordinates and a shared map.

## Data and random draws

Place DATA statements in the listing. Execution skips them. READ scans the listing
in line and statement order, independent of jumps. Use comma-separated signed
integer literals or quoted strings. READ takes a comma-separated list of destinations.
It assigns each matching item before continuing. A type error leaves the offending
item available for the next READ. Reading past the end reports `Out of DATA`.
RESTORE rewinds, and `RESTORE 100` starts searching at existing line 100.

```basic
10 DATA "North",1,"South",-1
20 READ direction$,delta
30 PRINT direction$,delta
40 RESTORE 10: READ first$
50 PRINT first$
```

`RND(n)` returns an integer from 1 through n. Negative bounds are errors. `RND(0)`
returns the previous draw or zero before the first draw. RUN, NEW and successful LOAD
start with seed 1. `RANDOMIZE expression` sets the unsigned 32-bit seed, treating
zero as 1, and clears the previous result.

To reproduce a sequence, update the unsigned state by XOR with itself shifted left
13, then right 17, then left 5, using the updated state at each step and discarding
bits outside 32 bits. For positive n, discard states above the largest multiple of n
that fits in 32 bits. Return `1 + ((state - 1) MOD n)`. With seed 17, successive
calls to `RND(100)`, `RND(0)` and `RND(6)` yield 40, 40 and 2.

## Graphics and sound

Try [FLIGHT.BAS](../../examples/basic/FLIGHT.BAS) on the V2 machine. Media
statements run in numbered programs. Numeric functions also work at the
prompt. The built-in function names below are reserved for calls when
followed by parentheses. A scalar such as `key` is still valid.

```basic
10 SCREEN 640,480
20 RAINBOW
30 SPRITE 1,"/DEMO/SHIP.PX",2
40 POSITION 1,304,360
50 REPEAT
60 MOVE 1,4*(KEY(RIGHT)-KEY(LEFT)),0
70 IF TAP(SPACE) THEN SOUND "ZAP"
80 FLIP
90 UNTIL TAP(ENTER)
100 SCREEN OFF
```

### Frames and sprites

`SCREEN 640,480` opens a [CORE](../abi/libgfxcore-v1.md) graphics session.
The top left is (0,0). Positive y points down. Coordinates are signed
16-bit pixel values. Drawing clips to the screen. `FLIP` draws paper,
sprites and then the queued marks, and waits for publication. Paper, ink
and sprites persist. Draw marks again for each frame.

| Statement | Effect |
| --- | --- |
| `PAPER n` | Set the background index, initially 0. |
| `INK n` | Select the drawing index, initially 7. Both indices range from 0 to 15. |
| `FILL SCREEN` | Set paper to the current ink and discard queued marks. |
| `PLOT x,y` | Queue one pixel in the current ink. |
| `LINE x1,y1,x2,y2` | Queue a line between two points. |
| `BOX x,y,w,h` | Queue a filled rectangle with positive width and height. Up to 64 marks fit in one frame. |
| `SPRITE slot,path$[,scale]` | Load a 16 × 16 PX file into slot 0 to 15. Scale 1 is the default. Scale 2 doubles each dimension. Replacing art preserves position. |
| `POSITION slot,x,y` | Set the top left of a loaded sprite, initially (0,0). |
| `MOVE slot,dx,dy` | Add a displacement. Read the result with `SPRITEX(slot)` and `SPRITEY(slot)`. |
| `SPRITE slot,OFF` | Remove the sprite. |
| `SCREEN OFF` | Close graphics, clear the scene and return to the console. |

A [PX file](../../examples/basic/SHIP.PX) contains sixteen lines of sixteen
hex digits. Index 0 is transparent in a sprite. The initial palette in
index order, with each entry written as six hexadecimal RGB digits, is

```text
000000 1D2B53 7E2553 008751 AB5236 5F574F C2C3C7 FFF1E8
FF004D FFA300 FFEC27 00E436 29ADFF 83769C FF77A8 FFCCAA
```

### Display Copper

`RGB(r,g,b)` packs three components from 0 to 255 into a 24-bit colour,
red in the high byte. Use a loop to build a gradient.

```basic
10 SCREEN 640,480
20 COPPER BEGIN
30 FOR i=0 TO 119
40 AT LINE i*4 INK 0,RGB(14,2*i,80+i)
50 NEXT i
60 COPPER END
70 FLIP
80 REPEAT: UNTIL TAP(SPACE)
```

Each `AT LINE y INK n,colour` changes palette entry n starting at row y.
Rows range from 0 to 479 and must never decrease. The list holds 1 to
1,023 moves with up to eight per row. BASIC checks each move at its source
line and sends the whole list only at `COPPER END`. A bad move leaves the
previous list untouched until normal error cleanup returns to the console.
`COPPER OFF` cancels the draft and restores the baseline palette.
`RAINBOW [phase]` installs a repeating six-colour gradient on ink 0 outside
a block. Phase shifts it by five-pixel bands modulo 96. Use paper 0 to see it.

### Input, music and breaks

* `KEY(LEFT)` reads a held key. `TAP(SPACE)` consumes one pending press.
  Multiple presses before a read coalesce. Both return 1 or 0. Use LEFT,
  RIGHT, UP, DOWN, SPACE, ENTER or an SDL scancode from 0 to 511.
* `JOY(slot,LEFT)` reads a D-pad direction or the left stick past ±12000.
  Use slots 0 to 3 and LEFT, RIGHT, UP, DOWN, FIRE (A) or a button number
  from 0 to 31. Disconnect clears the slot. Controller events reach the
  [foreground graphics owner](../abi/kernel-v5.md#console-input).
* `MUSIC "/MUSIC/TEST.MOD"` loads and starts a tracker module. `MUSIC STOP`
  stops and unloads it. `SOUND "ZAP"` plays a falling pulse tone on a
  separate synth voice. `SOUND note[,ms]` plays MIDI note 0 to 127 for
  1 to 10000 ms, default 175. Both are asynchronous. The interpreter
  services [LIBSND](../abi/libsnd-v1.md) between statements, so long file
  operations and blocking input can delay playback.
* Use `SCREEN OFF` before interactive text input. During graphics, polling
  consumes typed characters. They do not accumulate at the next prompt.
* STOP and Esc return the display to the console and silence audio.
  CONT clears the controls, restores the Copper list and restarts any
  module from the beginning. The next FLIP renders the preserved sprites
  and pending marks. Short effects are discarded. END, errors and a fresh
  RUN discard the media state. Standalone kernel device claims last until
  BASIC exits. A borrowed desktop display returns when the screen closes.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
