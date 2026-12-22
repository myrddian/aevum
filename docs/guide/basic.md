<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# A tour of ÆVUM BASIC

A hands-on walk through the BASIC prompt. [Languages](../software/languages.md#basic) describes the language and its limits.

Type `basic` at the guest shell prompt. At `BASIC>`, enter each line and press Enter.

```basic
10 FOR I = 1 TO 5
20 PRINT I; " squared is "; I*I
30 NEXT I
RUN
```

Try `20 PRINT I; " cubed is "; I*I*I` and `RUN` again. Use `LIST` to see your program.
`SAVE "/WORK/CUBES.BAS"` writes it to the guest disk. Type `QUIT` and run
`/WORK/CUBES.BAS` directly at the shell. Use a persistent disk to keep your changes.

Run [`/DEMO/SQUARES.BAS`](../../examples/basic/SQUARES.BAS) or
[`/DEMO/DEAL.BAS`](../../examples/basic/DEAL.BAS) from the guest shell.
To pause a shuffle halfway through, try this inside BASIC.

```basic
LOAD "/DEMO/DEAL.BAS"
65 IF card=3 THEN STOP
RUN
PRINT card, name$(1)
CONT
```

The first two names are Ada and Sam. You should see `3 Jo` at the break, then Jo
and Lin after `CONT`. Type `LIST` to see how the string array changes as names
are drawn. Esc also pauses a running program.

Run [`/DEMO/WALK.BAS`](../../examples/basic/WALK.BAS) at the shell to see a recursive
maze solver. Stars trace the path from S to E. Dots show the dead end it explored
first. To inspect the call that finds the exit, start `basic` and enter

```basic
LOAD "/DEMO/WALK.BAS"
275 IF here=40 THEN STOP
RUN
PRINT x,y,here
CONT
PRINT x,y
```

At the exit you should see `5 5 40`. When the calls return, the original coordinates
are still `1 1`. Type `PRINT FN index(5,5)` to try the maze's indexing function.

On the V2 machine, run [`/DEMO/FLIGHT.BAS`](../../examples/basic/FLIGHT.BAS) from
the shell. Steer with the arrows or the first controller's D-pad or left stick.
Press Space or A to fire. Enter lands the ship and prints its coordinates.
The Display Copper changes the sky as you fly. The tracker plays
`/MUSIC/TEST.MOD` while the synthesizer plays the shot.

To inspect the ship in flight, start `basic` and enter

```basic
LOAD "/DEMO/FLIGHT.BAS"
RUN
```

Press Esc, then try `PRINT SPRITEX(1),SPRITEY(1)` and `CONT`. The music
restarts from the beginning. To make the sunset your own, replace line 530
with `530 AT LINE 450 INK 0,RGB(45,210,190)` and type `RUN`.

See `help basic`, the [language reference](../../spec/lang/basic-v1.md) or the
[ÆVUM BASIC design and roadmap](../../archive/designs/2026-12-13-aevum-basic-design.md).
