10 DATA "Ada","Lin","Jo","Sam"
20 DIM name$(4)
30 FOR i=1 TO 4: READ name$(i): NEXT i
40 FOR card=4 TO 1 STEP -1
50 pick=RND(card)
60 PRINT name$(pick): name$(pick)=name$(card)
70 NEXT card
80 END
