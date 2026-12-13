10 REM Find a route from S to E. Dots mark explored dead ends.
20 DIM maze(48)
30 RESTORE @map
40 i=0
50 REPEAT
60 READ maze(i):i=i+1
70 UNTIL i=49
80 x=1:y=1
90 PROC walk(x,y)
100 PROC draw
110 PRINT "Start ";x;",";y
120 PRINT "Route cells ";steps
130 END
200 DEF FN index(x,y)=y*7+x
210 DEF PROC walk(x,y)
220 LOCAL here
230 here=FN index(x,y)
240 IF found THEN ENDPROC
250 IF maze(here)<>0 THEN ENDPROC
260 maze(here)=1
270 IF here=40 THEN found=1
280 PROC walk(x,y+1)
290 PROC walk(x+1,y)
300 PROC walk(x,y-1)
310 PROC walk(x-1,y)
320 IF found THEN maze(here)=2:steps=steps+1
330 ENDPROC
400 DEF PROC draw
410 LOCAL x,y,here,tile$
420 WHILE y<7
430 FOR x=0 TO 6
440 here=FN index(x,y)
450 tile$=" "
460 IF maze(here)=9 THEN tile$="#"
470 IF maze(here)=1 THEN tile$="."
480 IF maze(here)=2 THEN tile$="*"
490 IF here=8 THEN tile$="S"
500 IF here=40 THEN tile$="E"
510 PRINT tile$;
520 NEXT x
530 PRINT
540 y=y+1
550 WEND
560 ENDPROC
600 @map
610 DATA 9,9,9,9,9,9,9
620 DATA 9,0,0,0,9,0,9
630 DATA 9,0,9,0,9,0,9
640 DATA 9,0,9,0,0,0,9
650 DATA 9,0,9,9,9,0,9
660 DATA 9,0,0,0,9,0,9
670 DATA 9,9,9,9,9,9,9
