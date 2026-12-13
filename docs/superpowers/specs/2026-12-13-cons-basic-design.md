<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS BASIC

**Design proposal · 13 December 2026**

A child should be able to type a game into the shell, stop it in mid-flight, ask how
much time a line costs, change a variable and carry on. The same listing should run on
the standard disk and on a future hardware machine.

**Phases 1 to 3 are implemented.** The [language reference](../../../spec/lang/basic-v1.md)
defines what runs today. Phases 4 and 5 and the extensions marked proposed are design ideas.
Try the [shuffle](../../../examples/basic/DEAL.BAS) from the shell with
`/DEMO/DEAL.BAS`. The version below adds a pause halfway through.

## What to borrow

Keep the numbered listing, immediate prompt and plain text files. Use BBC BASIC as
the model for growing from ten lines to a program with names, procedures and local
state. Give the machine its own dialect. Compatibility with historical binaries and
tokenized files is outside the scope.

| Influence | What the programmer gets |
| --- | --- |
| [BBC BASIC](https://www.bbcbasic.co.uk/bbcwin/tutorial/chapter16.html) | Named procedures and functions with [local variables](https://www.bbcbasic.co.uk/bbcbasic/mancpm/bbckey2.html) and recursion. Consider an assembly escape hatch later. |
| [Locomotive BASIC](https://www.cpcwiki.eu/index.php/Locomotive_BASIC) | AFTER and EVERY for independent timers, ink and paper colours, programmable characters and queued sound. |
| [AMOS and AMAL](https://amospromanual.dev/07-06-amal.html) | Give an object its own animation and movement while the main program keeps running. Use BASIC itself to describe that behaviour. |
| Sinclair BASIC | Make expressions easy to try at the prompt and errors easy to investigate. |
| Commodore BASIC | Let the curious inspect machine state. Decide the boundaries for PEEK and POKE before exposing shared memory or device registers. |
| QuickBASIC | Provide structured control flow, meaningful names and an editor that understands the current statement. |

## The first five releases

Each phase leaves a useful interpreter on the disk. The example in each row is the
test for moving to the next phase.

| Phase | Capability | Demonstration |
| --- | --- | --- |
| 1 · Classic | Named variables, strings, arrays, DATA, READ, RESTORE, RND, several statements per line, RENUM and CONT | Deal a repeatable hand from a list of names. Stop inside the loop, inspect an array, resume, renumber, save and run the file again. |
| 2 · Structured | DEF PROC, DEF FN, LOCAL, recursion, WHILE, REPEAT and named labels | Walk a maze recursively without overwriting the caller's coordinates. |
| 3 · Creative | Keyboard, joystick, sprites, graphics, sound, music and Display Copper | Fly a ship across a changing sky with a music track and a separate sound effect. |
| 4 · Living | Frame and beat timers, events and sprite behaviours | Spawn several independently moving enemies while the player's input stays responsive. |
| 5 · CONS | Lists, Lisp calls, profiling, program editing and reversible execution | Find a slow path in BASIC, step back, change an input and run the same path again. |

## Phase 1 · A listing worth keeping

```basic
10 DATA "Ada","Lin","Jo","Sam"
20 DIM name$(4)
30 FOR i=1 TO 4: READ name$(i): NEXT i
40 FOR card=4 TO 1 STEP -1
50 pick=RND(card)
60 PRINT name$(pick): name$(pick)=name$(card)
70 IF card=3 THEN STOP
80 NEXT card
90 END
```

At the break, try `PRINT card`, then `CONT`. The remaining names should come out
exactly once. `RUN` starts a fresh deal with a reproducible seed. `RANDOMIZE n`
selects another sequence. `RND(0)` repeats the last draw.

A saved execution position needs both a line and a statement within it. A return
address, loop body and interrupted program all use that same representation.
Editing a listing invalidates suspended control flow. RENUM rewrites literal branch
targets and RESTORE references together with their destinations. It leaves numbers
inside comments, string literals, arithmetic and DATA alone. A failed rewrite leaves
the original listing available.

## Phase 2 · Names for code and data

Run [WALK.BAS](../../../examples/basic/WALK.BAS) with `/DEMO/WALK.BAS` at the guest
shell. The solver reads a seven-by-seven maze from `@map` with a REPEAT loop. The
procedure `walk(x,y)` uses `FN index(x,y)` to address the shared array. Each call
marks its cell before visiting neighbours. A wall or a previously visited cell
ends the call immediately. The first route down leads to a dead end.

```text
#######
#S**# #
#.#*# #
#.#***#
#.###*#
#...#E#
#######
Start 1,1
Route cells 9
```

After reaching E, each returning call can still read its own `LOCAL here` and mark
the route with a star. Abandoned cells stay dotted. The drawing procedure uses
local coordinates in a WHILE loop. Neither procedure changes the starting pair.
The [walkthrough](../../../README.md#try-basic) pauses inside the deepest successful call.

Use suffixes to make the kind of value visible at the point of use.

| Example | Meaning |
| --- | --- |
| `score` | Signed 32-bit integer |
| `name$` | String |
| `speed!` | Proposed fixed-point number |
| `route@` | Proposed list |
| `ship#` | Proposed resource handle |
| `done?` | Proposed Boolean |

Line numbers are editing addresses. A label such as `100 @LOOP` gives a stable
target for `GOTO @LOOP` across RENUM. **Proposed extensions** include
calculated calls such as `GOSUB 1000+choice*100`
and relative jumps such as `GOTO -1` for the previous statement. These need explicit
rules for RENUM. Refuse a rewrite that cannot preserve a destination.

## Phase 3 · Raster BASIC

Run [FLIGHT.BAS](../../../examples/basic/FLIGHT.BAS) from the guest shell with
`/DEMO/FLIGHT.BAS`. Arrows or a controller steer the [ship](../../../examples/basic/SHIP.PX).
Space or A triggers a separate synth voice while the tracker plays. Enter lands.
Try the [pause and resume exercise](../../../README.md#try-basic) to inspect a sprite.

Start with the sky by itself. Press Space to return to the prompt.

```basic
10 SCREEN 640,480
20 COPPER BEGIN
30 AT LINE 0 INK 0,RGB(20,20,100)
40 AT LINE 120 INK 0,RGB(40,80,180)
50 AT LINE 240 INK 0,RGB(255,120,40)
60 AT LINE 360 INK 0,RGB(20,100,20)
70 COPPER END
80 FLIP
90 REPEAT: UNTIL TAP(SPACE)
```

Build the moves in guest memory and validate the whole list before submitting it
through [Graphics CORE](../../../spec/abi/libgfxcore-v1.md#display-copper). The
Display Copper changes colours at scanlines. BASIC runs once to prepare the list.
On failure, identify the offending line and keep the previous display. A gradient
generated in a loop must respect the device's move budget too.

[LIBSCENE](../../../spec/abi/libscene-v2.md) handles sprites. Tilemap commands
remain a possible extension.
`FLIP` presents a frame. `PAPER`, `INK`, `FILL SCREEN` and a built-in `RAINBOW`
work before the author has drawn any assets. See the
[creative commands](../../../spec/lang/basic-v1.md#graphics-and-sound) for limits and examples.

## Phase 4 · Time and sprite brains

```basic
10 TEMPO 132
20 EVERY 1 BEAT GOSUB @KICK
30 EVERY 30 FRAMES GOSUB @SPAWN
40 AFTER 10 SECONDS GOSUB @FINISH
50 WAIT
100 @KICK
110 DRUM "KICK"
120 RETURN
```

Allow frames, milliseconds, seconds and beats. Dispatch due handlers between
statements, in a defined order, without re-entering a busy handler. Use guest
time. Queue known audio events ahead through [LIBSND](../../../spec/abi/libsnd-v1.md).
A BASIC callback can run late. Precise musical timing requires scheduled sound.

A sprite brain is a cooperative BASIC execution context. Each instance has a program
position, local state and a bounded control stack. SELF identifies the instance.
YIELD sleeps until the next frame. A per-frame statement budget catches a brain that
forgets to yield. Destroying a sprite cancels its brain before reusing the slot.

```basic
10 SCREEN 640,480
20 SPRITE 1,"SHIP.PX"
30 POSITION 1,320,400
40 EVERY 30 FRAMES GOSUB @SPAWN
50 MUSIC "SPACE.MOD"
100 FOREVER
110 IF KEY(LEFT) THEN MOVE 1,-4,0
120 IF KEY(RIGHT) THEN MOVE 1,4,0
130 IF KEY(SPACE) THEN GOSUB @FIRE
140 IF HIT(1) THEN GOTO @DEAD
150 FLIP
160 NEXT
200 @SPAWN
210 enemy#=NEWSPRITE("ALIEN.PX")
220 POSITION enemy#,RND(640)-1,0
230 BRAIN enemy#,@FALL
240 RETURN
300 @FALL
310 MOVE SELF,0,2
320 IF Y(SELF)>480 THEN DESTROY SELF
330 YIELD
340 GOTO @FALL
400 @FIRE
410 shot#=NEWSPRITE("SHOT.PX")
420 POSITION shot#,X(1),Y(1)
430 VELOCITY shot#,0,-8
440 SOUND "ZAP"
450 RETURN
500 @DEAD
510 MUSIC STOP
520 PRINT "GAME OVER"
530 END
```

The names above stand for future game assets. Decide how automatic motion retires
off-screen shots, how HIT consumes collisions and how a held key repeats before
freezing this API. Candidate properties include X, Y, DX, DY, AGE and FRAME.

## Phase 5 · The CONS in BASIC

### Lists and the Lisp bridge

```basic
10 route@ = [10,20,30]
20 route@ = CONS(5,route@)
30 PRINT CAR(route@)
40 map@ = [[1,1,1],[1,0,1],[1,1,1]]
50 PRINT map@(2,2)
```

This should print 5 and 0. Establish value ownership, indexing, error propagation
and limits on nested data before adding `LISP("(+ 20 22)")` or named calls such as
`USE LISP "PATHFIND.LSP"` followed by `route@=LISP.FINDPATH(map@,x,y)`. Start with
copied values. A BASIC handle must never become a dangling pointer into a Lisp heap.

### Ask the program what happened

* `PROFILE RUN` reports calls and guest clocks per line. Separate interpreter work,
  waiting and queued device work. `CLOCK RESET`, `PRINT CLOCK`, `FPS`, `MISSED`,
  `FREE`, `SPRITES FREE` and `TRAM FREE` expose the corresponding counters.
* `LINE$(i)` and `PROGRAMSIZE` read the listing. `WRITE LINE 40,"PRINT 42"` stages
  a change for a statement boundary. Validate suspended return addresses and event
  targets before applying it.
* `BACK 5` rewinds five statements in a bounded history. Capture the data cursor,
  random state, variables, arrays and control stacks. Mark file writes, external
  calls and other irreversible effects as boundaries. Explain where rewind stopped.
* `WHY` retains the last error and suggests a concrete repair. For division by zero,
  show the expression, its line and an example guard such as `IF divisor<>0 THEN ...`.

### Small conveniences with character

`ROLL(2,6)` sums two dice. `CHANCE(25)` succeeds a quarter of the time. `PICK(route@)`
chooses a list member. All three use the same seeded generator as RND. `NAP 10`
waits ten frames. `MAGIC` prints available machine features. `PANIC` cancels this
interpreter's handlers, brains and sounds and returns control to the prompt.

## Implementation boundary

Keep the interpreter in guest C under [system/basic](../../../system/basic).
Build it with cons32cc and use the existing guest ABI for files, consoles and
devices. Keep the prompt usable from both the text shell and a desktop pane.
No host-side BASIC engine is required. Consider native compilation for measured
hot procedures after the interpreter defines their observable behaviour.

For each release, exercise the installed interpreter through the emulated console.
Check saved source, error recovery and the shell exit code. For graphics and sound,
also check the submitted frame and scheduled audio on the emulated devices.
