<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 Logo v1

The [Logo workspace](../tools/logo-v1.md) runs the same interpreter at the
prompt, in lessons and in the editor. This dialect implements the vocabulary
in [words.c](../../system/logo/words.c). The [language proposal](../../docs/superpowers/specs/2026-12-13-logo-language-design.md)
contains the teaching examples and intended semantics. This page describes the
current implementation and its limits.

## Programs and values

Program names are case insensitive. A name starts with an ASCII letter and may
include digits, underscore and a final question mark. A double quote at the
start of a token quotes a word. A colon looks up a variable. Square brackets
create data, preserving nested lists. A semicolon starts a line comment.
Use a backslash to escape a delimiter in a word. Outside procedure headers and
END lines, a program is a sequence of expressions. Whitespace separates inputs.
Use `SETXY 10 -20` for a negative second input and `10 - 20` for subtraction.

```logo
MAKE "PATH [FD 40 RT 120]
PRINT FIRST :PATH
REPEAT 3 :PATH
RUN SENTENCE "FD 20
```

Prefix calls take their normal number of expressions from left to right.
Parentheses can group an expression or supply more inputs to SUM, PRODUCT,
LIST, WORD, SENTENCE, PRINT, SHOW and TYPE. Within an input, multiplication
and division bind before addition and subtraction, then one comparison.
`PRINT SUM 2 3 * 4` prints 14. `PRINT (SUM 2 3) * 4` prints 20. The prompt
echoes a bare result. Use PRINT or SHOW inside a program. PRINT omits outer
list brackets and SHOW keeps them. TYPE leaves the line open.

Numbers use checked signed thousandths, with magnitude up to 2147483.647.
Rounding at conversion and scaled product or division takes ties away from
zero. INT truncates towards zero. Trigonometric arguments and angles use
degrees. POWER uses an integer exponent. TRUE and FALSE are the truth words.
Arithmetic interprets numeric words by value. Other word comparisons ignore case.
RANDOM takes a positive integer upper bound, excluded from its range.
RERANDOM seeds a 32-bit xorshift generator, with zero replaced by one.

## Procedures and evaluation

TO starts a definition with colon-prefixed inputs. END occupies its own line.
A source check gathers headers before checking call syntax so procedures may
refer to each other. A failed definition check keeps the installed table.
Literal instruction lists are checked when executed. Procedure inputs and LOCAL
bindings have dynamic scope. MAKE assigns the nearest binding or creates a
global. LOCALMAKE binds in the current call. OUTPUT returns a value and STOP
returns without one. Falling off the end has the same effect as STOP.
A top-level STOP ends the program. Escape cancels all active calls.

```logo
TO TWICE :X
  OUTPUT :X * 2
END
PRINT MAP "TWICE [1 2 3]
PRINT REDUCE "SUM [1 2 3 4]
```

MAP, FILTER and FOREACH take the name of a unary procedure and a list.
REDUCE takes a binary reporter and folds a nonempty list from the left.
APPLY invokes a named procedure on already evaluated inputs. RUN executes a
list in the current environment. RUNRESULT takes a single expression and
returns its result in a list, or the empty list for a command. IF, IFELSE,
WHILE, FOREVER and REPEAT execute instruction lists. WHILE takes a test list.
REPCOUNT is one-based and refers to the innermost active REPEAT.

PROCEDURES and GLOBALS list user names. TEXT reports parameter names and
tokenised body lines. PO prints a reconstructed definition. At the prompt
use `SAVE "TREE` and `LOAD "TREE` to save and open source through the workspace.

## Turtle and devices

Home is [0 0] at pixel (240,160). X increases right and Y increases up.
Heading zero faces up, positive turns are clockwise. FD and BK move along
the heading, RT and LT turn in place. SETXY, SETPOS, SETX, SETY and HOME
respect the pen. HOME also faces north. CS clears and homes. CLEAN only
clears. The initial pen is down with ink 0, size 1, on paper 7. Pen sizes
are integers 1–16. SETBG changes unmarked paper and erased pixels. LABEL
draws horizontal text at the current position.

WRAP is the default, repeating the 480 × 320 paper across both axes.
FENCE rejects moves outside X −240 to 239 and Y −159 to 160 before marking.
WINDOW permits off-paper motion and clips the drawing. Walking reveals
successive samples of an integer line. Movement rounds its endpoint to
thousandths and the visible ink to pixels. The animated turtle is an overlay.

READWORD, READLIST and READCHAR wait for input. ASK prints a question and
reads a word. KEYP? tests the program's character queue. MOUSEPOS and BUTTON?
report the canvas pointer and primary button. WAIT takes ticks of 1/60 second.
TONE and NOTE take Hz or a MIDI note number followed by ticks.
`PLAY [[60 12] [REST 6] [67 24]]` plays two notes with a rest between them.

## Resource limits

| Resource | Limit |
| --- | --- |
| Prompt or individual source token | 511 bytes |
| Inputs to a call | 12 |
| User procedures and active user calls | 96 definitions, 256 calls |
| Bindings and evaluator frames | 640 bindings, 1,536 frames |
| Reader nesting | 63 nested lists |
| Value space per workspace | 20,000 cells including sentinels, 96,000 bytes for word storage |
| Formatted value | 4,095 bytes |
| Prompt history | 32 entries |

The evaluator uses explicit frames and copies live values between spaces
at safe points. A suspended lesson retains its own values and paper. The
interpreter yields between evaluation slices and during moves, sounds and
reads. Parsing, collection, individual list operations, presentation and
file calls are synchronous. Large inputs can delay the next poll. An error
preserves completed assignments and marks. Memory limits may be reached
before the editor's byte limit.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
