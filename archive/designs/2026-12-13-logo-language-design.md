<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 Logo language

**Proposal · 13 December 2026.** The [Logo application](2026-12-13-logo-application-design.md)
uses this language at the prompt, in the editor and in every lesson. This describes a
CONS-32 dialect. It makes no compatibility claim for a particular historical implementation.

## Teach the turtle a word

Type `FD 60 RT 90` four times. The turtle draws a square. Recall the last line, then
change it to `REPEAT 4 [FD 60 RT 90]`. Give the idea a name and a size.

```logo
TO SQUARE :SIDE
  REPEAT 4 [FD :SIDE RT 90]
END

TO FLOWER :PETALS :SIDE
  REPEAT :PETALS [SQUARE :SIDE RT 360 / :PETALS]
END

FLOWER 12 60
```

A child can now use `SQUARE` anywhere they could have used `FORWARD`. They can also
construct a program out of ordinary data.

```logo
MAKE "STEP [FD 40 RT 120]
PRINT FIRST :STEP
REPEAT 3 :STEP
RUN SENTENCE "SQUARE 50
```

This prints `FD`, draws a triangle, then calls the procedure with 50. The name STEP
belongs to Logo's variable space. The Step button belongs to the application.

## Reading a program

- Source is printable ASCII with tab and line breaks. Accept LF or CRLF. Retain spelling,
  spacing, comments and source locations for editing. A semicolon starts a comment through
  the end of the line. A backslash quotes the following character, including a space,
  bracket, semicolon or operator. A final backslash joins the next line.
- Separate tokens at whitespace, brackets, parentheses and unescaped operators. Recognise
  the longest operator first. Names begin with a letter and may include letters, digits,
  underscores and a final question mark. Compare names without ASCII case distinctions.
  Built-in aliases are reserved in the procedure namespace only.
- A leading double quote makes the rest of that token a literal word. There is no closing
  quote. A lone double quote gives the empty word. A colon looks up a variable.
  Bare names invoke procedures. `TRUE` and `FALSE` are zero-input reporters.
- Brackets read an immutable list. Inside, ordinary tokens are words, including any
  leading quote or colon. Only nested brackets make sublists. Parentheses and operators
  are data tokens until evaluation. Preserve escaped boundaries so that `RUN` does not
  split a constructed word containing a space. An empty list is distinct from an empty word.
- A logical line contains zero or more instructions. Open brackets and parentheses
  continue across lines. The prompt supplies a continuation line until balanced.
  Reject a stray closer immediately. A missing input on a finished line points to the
  call on that line. A list supplied as code is one sequence with line locations retained.
- `TO name :input ...` starts a top-level definition. Its header and matching `END`
  each occupy a line. Parameters are distinct. Nested definitions are errors. The
  prompt collects lines until END and adds the definition to the editable source.
  Escape cancels an unfinished entry without changing the previous definition.

### Expressions and calls

Read a prefix call using the procedure's declared input count. Read each input as an
expression, left to right. Parentheses group a single expression. A parenthesised call
of a variadic primitive takes all inputs up to its closing parenthesis. For instance,
`(SUM 1 2 3)` gives 6. Ordinary `SUM` takes two. All user procedures have fixed arity.

| Binding, tightest first | Rule |
| --- | --- |
| Atoms, grouped expressions, prefix calls | A call consumes its own inputs recursively |
| Unary minus | At the start of an expression, negate the next atom |
| `*`, `/` | Left associative |
| `+`, `-` | Left associative |
| `=`, `<>`, `<`, `>`, `<=`, `>=` | One comparison, group explicitly to nest |

A minus attached to digits after whitespace or an opening delimiter starts a
negative literal, as in `SETXY 10 -20`. Write `10 - 20` or `10-20` for subtraction.
`FD 10 + 2 * 3 RT 90` moves 16 then turns. `PRINT SUM 2 3 * 4` prints 14.
`PRINT (SUM 2 3) * 4` prints 20. Use parentheses to delimit a reporter before a comparison,
as in `IF (COUNT :PATH) > 0 [RUN :PATH]`.

A command completes without a value. A reporter supplies one. In the prompt only,
echo a top-level result on its own line. A discarded result in a program is an error,
as is a command used where a value is needed. Nested calls can draw or print before
they return a value. Evaluate each input once.

## Values and arithmetic

Words and lists are the two public data types. Numbers are words with a numeric
interpretation. Retain the spelling of quoted input such as `"007` for word operations.
Arithmetic accepts optional sign, decimal digits and at most one decimal point, with
at least one digit in all. Print computed results in decimal, omitting trailing
fractional zeroes. True and false are the only truth words, case insensitive.
Equality compares numeric words by value, other words ignoring ASCII case and lists
recursively by shape and value. Ordering is numeric.

Use signed thousandths with magnitude at most 2,147,483.647. Round nearest, ties
away from zero, on numeric conversion and each arithmetic result. Report overflow
and division by zero before committing that operation. Implement products and scaled
division with checked unsigned limbs under the [guest C rules](../../docs/coding-standard.md).
Never evaluate a potentially overflowing signed C expression. For example,
`1 / 3 * 3` gives 0.999. Angles are degrees. Require exact cardinal values for sine
and cosine and at most 0.001 absolute error elsewhere. Keep a higher precision unit
vector for motion so rounding a trigonometric report cannot bias long lines.

## Procedures and control

Collect headers before checking bodies so forward references and mutual recursion work.
Stage the whole editor revision. Reject duplicate names, bad headers or malformed
syntax before replacing the live procedure table. Resolve calls in executable lists
when invoked, since a procedure may have changed since the list was read. Cache parsed
calls by list identity and procedure-table revision. An interactive redefinition replaces
the previous source block only after successful checking. Preserve the old table on failure.

Inputs and `LOCAL` names have dynamic scope. Search from the current call out through
its callers, then globals. A declared but unassigned local hides an outer value.
`MAKE` updates the nearest binding, creating a global if none exists. `LOCALMAKE`
creates or updates a local in the current procedure. Locals disappear on return,
error or interruption. Procedure and variable names do not compete.

- Falling off the end or `STOP` returns without a result. `OUTPUT` returns one value.
  Both unwind to the nearest user procedure even inside `RUN`, a branch or a loop.
  Top-level STOP finishes the run. Top-level OUTPUT is an error.
- `REPEAT` evaluates its nonnegative integer count and list once. `REPCOUNT` starts at 1
  and sees the innermost active repeat, including through procedure calls. Outside a
  repeat it reports an error. Zero skips the body. `FOREVER` repeats until interrupted
  or unwound. `WHILE` evaluates its test list before each pass.
- `IF` and `IFELSE` execute only the chosen instruction list. `RUN` executes a list
  in the caller's environment. `RUNRESULT` evaluates one expression or instruction
  and returns a singleton result list or `[]` for no result. It does not catch OUTPUT.
- `APPLY` takes a procedure name and a list of already evaluated inputs. `MAP`,
  `FILTER` and `FOREACH` apply a named unary procedure in order. MAP collects
  results, FILTER keeps original elements for true results and FOREACH expects
  commands. `REDUCE` folds a named binary reporter left over a nonempty list.

```logo
TO DOUBLE :N
  OUTPUT :N * 2
END

TO TOTAL :XS
  IF EMPTY? :XS [OUTPUT 0]
  OUTPUT (FIRST :XS) + TOTAL BUTFIRST :XS
END

PRINT MAP "DOUBLE [1 2 3]
PRINT TOTAL [1 2 3 4]
PRINT APPLY "SUM [8 9]
```

Expected output is `2 4 6`, then `10`, then `17`. These programs work with the
turtle hidden and demonstrate procedure values by name, list traversal and recursion.

### Vocabulary for the first complete release

Each space-separated name in a row has the indicated ordinary input count. A slash
joins aliases. A plus permits more inputs inside parentheses. The examples and help
index should come from the same primitive descriptions as the evaluator.

| Inputs | Names | Meaning |
| --- | --- | --- |
| 2+ | `SUM PRODUCT WORD LIST SENTENCE/SE` | Add, multiply, concatenate words, collect values, or concatenate lists treating a word as one item |
| 2 | `DIFFERENCE QUOTIENT REMAINDER MODULO POWER` | Subtract, divide, integer remainder with dividend sign, integer modulus with divisor sign, integer exponent |
| 1 | `MINUS ABS INT ROUND SQRT SIN COS ARCTAN` | Negate, magnitude, truncate toward zero, nearest integer, nonnegative root, degree functions |
| 1 | `RANDOM RERANDOM` | Uniform integer in [0,n) for positive integer n, or seed the generator with an integer |
| 2 | `EQUAL? LESS? GREATER? AND OR` | Comparisons and eager Boolean operations |
| 1 | `NOT NUMBER? WORD? LIST? EMPTY? NAME? PROCEDURE?` | Negation and predicates, NAME? tests for a bound value |
| 1 | `FIRST LAST BUTFIRST/BF BUTLAST/BL COUNT REVERSE` | Operate on words or lists, preserve nested values |
| 2 | `ITEM MEMBER? FPUT LPUT` | One-based selection, membership, prepend or append an element to a list |
| 1 | `THING LOCAL OUTPUT/OP` | Look up by name, declare one local, return a value |
| 2 | `MAKE LOCALMAKE` | Assign a name and value |
| 0 | `STOP REPCOUNT TRUE FALSE PROCEDURES GLOBALS` | Return, iteration, truth words, sorted lists of user procedure names or assigned globals |
| 1 | `RUN RUNRESULT FOREVER TEXT` | Evaluate code, collect result, loop, or report a procedure's header inputs and body as lists of tokens |
| 2 | `REPEAT WHILE IF APPLY MAP FILTER FOREACH REDUCE` | Control and higher-order operations |
| 3 | `IFELSE` | Test, true instructions, false instructions |
| 1+ | `PRINT/PR SHOW TYPE` | Space-separated output. PRINT omits outer list brackets, SHOW retains them, TYPE omits outer brackets and final newline |
| 0 | `READWORD READLIST/RL READCHAR KEYP? MOUSEPOS BUTTON?` | Line as one word or parsed data, one character, queued character available, canvas position, primary button held on canvas |
| 1 | `ASK WAIT PLAY` | Print a question and report a word, delay in sixtieths of a second, play a list of [note ticks] pairs |
| 2 | `TONE NOTE` | Positive frequency in Hz or MIDI note number, then duration in ticks |
| 1 | `SAVE LOAD PO` | Save source, open source or print the definition of a named user procedure |

At the idle prompt, `SAVE "FLOWER` writes the editor's source to
`/WORK/LOGO/FLOWER.LGO`. `LOAD "FLOWER` opens it for editing. Accept a single file
stem or a name ending in .LGO. Ask before overwriting or replacing unsaved work.
Treat SAVE and LOAD as standalone workspace instructions. Reject them inside programs,
generated lists and lessons so that running an example cannot change files or replace
the active source. `PO "FLOWER` displays the complete TO through END source.

FIRST, LAST, BF and BL on empty input and ITEM outside the sequence are errors.
READLIST never executes input. Reserve application shortcuts even during reads.
MOUSEPOS reports the last valid canvas point, initially home. Ignore clicks on
controls. Tick counts are nonnegative integers. PLAY uses MIDI numbers 0 through
127 and the word REST. For example, `PLAY [[60 12] [64 12] [REST 6] [67 24]]`.
Time and audio waits suspend just the evaluation. Seed each fresh workspace with 1.
Use unsigned 32-bit xorshift with left 13, right 17 and left 5 in order, replacing
zero seeds with 1. Subtract one from each nonzero output and reject the incomplete
last bucket before reducing modulo n. A drawing reset leaves this sequence alone.

## The turtle

The 480 × 320 paper has home at (0,0), positive Y up and 0° pointing north.
Turn clockwise for positive angles. Project to pixel (240 + round(x), 160 − round(y)).
One step equals one pixel. Store positions in thousandths, normalise heading to
[0,360) and round each displacement component once at the end of each move.
Positive distance adds `distance * sin(heading)` to X and `distance * cos(heading)` to Y.
A turn never marks the paper.

| Inputs | Names | Meaning |
| --- | --- | --- |
| 1 | `FORWARD/FD BACK/BK RIGHT/RT LEFT/LT` | Signed distance or turn |
| 1 | `SETHEADING/SETH SETX SETY SETPOS` | Set angle, coordinate or [x y] |
| 2 | `SETXY` | Move to x y without turning |
| 0 | `HOME POS XCOR YCOR HEADING` | Move to origin then face north, or report position, X, Y or angle |
| 0 | `PENUP/PU PENDOWN/PD PENERASE/PE PENDOWN?` | Lift, draw in ink, draw in paper colour, or test contact |
| 1 | `SETPENCOLOR/SETPC SETPENSIZE SETBACKGROUND/SETBG` | Ink index 0–15, integer diameter 1–16 or paper index 0–15 |
| 0 | `PENCOLOR PENSIZE BACKGROUND SHOWTURTLE/ST HIDETURTLE/HT SHOWN?` | Inspect style, show, hide or test visibility |
| 0 | `CLEAN CLEARSCREEN/CS WRAP FENCE WINDOW` | Erase ink, erase and home, or select edge behaviour |
| 1 | `LABEL` | Print a horizontal word or list on the paper at the turtle, preserving pose |

Start visible, down, ink 0, paper 7, size 1 and WRAP. HOME respects the pen.
CS never draws a return line. CLEAN and CS preserve style, visibility and edge mode.
SETBG changes unmarked paper, including erased pixels. Use a separate unmarked
sentinel in RAM. A line includes both endpoints. Use integer Bresenham on the
unwrapped path. With positive dx and dy magnitudes and initial error dx − dy,
take the X step when twice the old error ≥ −dy and the Y step when it ≤ dx.
Subtract dy on X and add dx on Y. Stamp a filled disk at each sample. Centre even
diameters half a pixel right and down. Clip labels and brush footprints. Animation
reveals successive samples of that same line.

- **WRAP** tiles the path at the paper edges. Draw through column 479 then resume at
  column 0 without connecting them across the paper. Wrap the continuous endpoint
  by whole widths and heights into X in [-240,240) and Y in (-160,160]. Project
  rounded edge pixels modulo the dimensions. Split corner crossings on both axes.
- **FENCE** checks the entire move against the inclusive pixel-centre bounds
  X −240…239 and Y −159…160. Reject a crossing before moving or drawing.
- **WINDOW** permits off-paper motion within numeric range. Clip only the ink and
  turtle display. On leaving WINDOW, WRAP normalises the pose without ink.
  Selecting FENCE outside its bounds requires moving back first.

A useful recursion test is a tree whose trunk returns to its starting point.

```logo
TO TREE :SIZE
  IF :SIZE < 5 [STOP]
  FD :SIZE
  LT 30
  TREE :SIZE * 0.7
  RT 60
  TREE :SIZE * 0.7
  LT 30
  BK :SIZE
END

PU SETXY 0 -120 PD
TREE 60
```

## Conformance examples

Start fresh for each row. Test the evaluator with an in-memory paper and scripted
events, then repeat through the [application checks](2026-12-13-logo-application-design.md#verification).

| Input or scenario | Required observation |
| --- | --- |
| `REPEAT 4 [FD 60 RT 90]` | Four edges, POS [0 0], HEADING 0, 240 distinct marked pixels |
| `PU SETXY 238 0 PD RT 90 FD 4` | Ink only at columns 478, 479, 0, 1, 2 on row 160. XCOR −238 |
| `FENCE FD 161` | Edge error, blank paper, unchanged pose |
| `WINDOW FD 170 BK 170` | One visible vertical segment, home, no wrap |
| `REPEAT 2 [REPEAT 2 [PR REPCOUNT] PR REPCOUNT]` | 1, 2, 1, 1, 2, 2 on six lines |
| `MAKE "X 7`, then call a procedure with input X = 3 that calls a helper doing `MAKE "X 4` | Caller sees 4, global stays 7 |
| `PRINT FIRST [[A B] C]` and `SHOW FIRST [[A B] C]` | `A B` and `[A B]` |
| `IFELSE FALSE [FD 1 / 0] [FD 1]` | Only the second list runs, YCOR 1 |
| `PR 2147483.647 + 0.001` | Range diagnostic, no wrapped result |
| Tree above | 127 forward and 127 back moves, POS [0 -120], HEADING 0 |
| Define two mutually recursive predicates, interrupt one, call the other with its base case | Clean stack, definitions intact |
| Store a call list, redefine its procedure with a different arity, then RUN it | Check the new input count before calling |

Examples define the intended dialect. Before shipping, publish versioned language
and tool specifications under `spec/` against passing guest tests. Record any later
dialect extensions explicitly.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
