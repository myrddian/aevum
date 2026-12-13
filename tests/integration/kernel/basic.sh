#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Run BASIC on the installed disk, including shell dispatch and keyboard breaks.
set -eu
mcp=$1
kernel=$2
system_img=$3
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"basic-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=1500000
. "$(dirname "$0")/session.sh"

start basic
cmd 'run /demo/squares.bas' 20000000
cmd 'basic' 20000000
cmd 'print -(2+3)*4, 7 mod 3'
cmd '30 next i'
cmd '10 for i=3 to 1 step -1'
cmd '20 print 0'
cmd '20 gosub 60'
cmd '40 end'
cmd '50 rem deleted'
cmd '50'
cmd '60 print \"n=\";i'
cmd '70 return'
cmd 'list'
cmd 'run' 4000000
cmd 'save \"/work/test.bas\"' 5000000
cmd 'new'
cmd 'list'
cmd 'load /work/test.bas' 5000000
cmd 'load /README.TXT' 5000000
cmd 'run' 4000000
cmd 'quit' 5000000
cmd 'run basic /work/test.bas' 20000000
finish

expect_lines 1 '/> run /demo/squares.bas' '/>' '1 squared is 1' '2 squared is 4' \
    '3 squared is 9' '4 squared is 16' '5 squared is 25' 'exit 0'
expect_lines 3 'BASIC> print -(2+3)*4, 7 mod 3' 'BASIC>' '-20 1'
expect_lines 13 'BASIC> list' 'BASIC>' '10 for i=3 to 1 step -1' '20 gosub 60' \
    '30 next i' '40 end' '60 print "n=";i' '70 return'
expect_lines 14 'BASIC> run' 'BASIC>' 'n=3' 'n=2' 'n=1'
expect_lines 17 'BASIC> list' 'BASIC>'
expect 19 'BASIC> load /README.TXT' '.[0] | contains("at /README.TXT line 1")'
expect_lines 20 'BASIC> run' 'BASIC>' 'n=3' 'n=2' 'n=1'
expect_lines 22 '/> run basic /work/test.bas' '/>' 'n=3' 'n=2' 'n=1' 'exit 0'

start control
cmd 'run basic' 20000000
cmd '10 input a'
cmd '20 if a<>42 then 50'
cmd '30 print a/2'
cmd '40 end'
cmd '50 goto 10'
cmd 'run'
cmd '7'
cmd '42'
cmd '10 a=1/0'
cmd 'run'
cmd '10 goto 10'
cmd 'run'
push $((0x01010029))
clocks 2000000
screen
cmd 'new'
cmd '10 for i=3 to 1'
cmd '20 print 1/0'
cmd '30 next'
cmd '40 if 1 then print 6*7'
cmd 'run'
cmd 'print 2147483647+1'
cmd 'print 2147483648'
cmd 'quit' 5000000
finish

expect_lines 9 '? 42' 'BASIC>' '21'
expect_lines 11 'BASIC> run' 'BASIC>' '? Division by zero in 10'
expect_lines 14 'BASIC> run' 'BASIC>' '? Break in 10'
expect_lines 20 'BASIC> run' 'BASIC>' '42'
expect_lines 21 'BASIC> print 2147483647+1' 'BASIC>' '-2147483648'
expect_lines 22 'BASIC> print 2147483648' 'BASIC>' '? Number out of range'
expect_lines 23 'BASIC> quit' '/>' 'exit 0'

start limits
cmd 'basic' 20000000
cmd '10 gosub 10'
cmd 'run'
cmd '10 for i=1 to 2'
cmd '20 for j=1 to 3'
cmd '30 s=s+i*j'
cmd '40 next j'
cmd '50 next i'
cmd '60 print s'
cmd 'run' 5000000
cmd 'run' 5000000
cmd '70 goto 99'
cmd 'save \"/work/bad jump.bas\"' 5000000
cmd 'quit' 5000000
cmd 'run \"/work/Bad Jump.BAS\"' 20000000
finish

expect_lines 3 'BASIC> run' 'BASIC>' '? Stack full in 10'
expect_lines 10 'BASIC> run' 'BASIC>' '18'
expect_lines 11 'BASIC> run' 'BASIC>' '18'
expect_lines 15 '/> run "/work/Bad Jump.BAS"' '/>' '18' '? No such line in 70' 'exit 1'

start deal
cmd 'run /demo/deal.bas' 25000000
cmd 'basic' 20000000
cmd 'load /demo/deal.bas' 5000000
cmd '65 if card=3 then stop'
cmd 'run' 6000000
cmd 'print CARD, name$(1)'
cmd 'cont' 4000000
cmd 'renum 100,5' 4000000
cmd 'save /work/deal.bas' 5000000
cmd 'new'
cmd 'load /work/deal.bas' 5000000
cmd 'run' 6000000
cmd '130'
cmd 'cont'
cmd 'randomize 17: print rnd(100)'
cmd 'print rnd(0),rnd(6)'
cmd 'randomize 17: print rnd(100)'
finish

expect_lines 1 '/> run /demo/deal.bas' '/>' Ada Sam Jo Lin 'exit 0'
expect_lines 5 'BASIC> run' 'BASIC>' Ada Sam 'Stopped in 65'
expect_lines 6 'BASIC> print CARD, name$(1)' 'BASIC>' '3 Jo'
expect_lines 7 'BASIC> cont' 'BASIC>' Jo Lin
expect_lines 12 'BASIC> run' 'BASIC>' Ada Sam 'Stopped in 130'
expect_lines 14 'BASIC> cont' 'BASIC>' '? Cannot continue'
expect_lines 15 'BASIC> randomize 17: print rnd(100)' 'BASIC>' 40
expect_lines 16 'BASIC> print rnd(0),rnd(6)' 'BASIC>' '40 2'
expect_lines 17 'BASIC> randomize 17: print rnd(100)' 'BASIC>' 40

start addresses
cmd 'basic' 20000000
cmd '1 data 3,\"go:4\"'
cmd '2 read n,s$:gosub 5:goto 4'
cmd '3 rem :goto 99'
cmd '4 if n=3 then 7'
cmd '5 stop:print s$+\"!\":return'
cmd '7 restore 1:read n:print n'
cmd 'renum 20,5' 4000000
cmd 'list'
cmd 'run'
cmd 's$=\"changed\"'
cmd 'cont'
cmd 'read word$'
cmd 'if word$=\"go:4\" then print 9'
cmd 'read missing'
cmd '50 goto 99'
cmd 'renum'
cmd 'list'
finish

expect_lines 9 'BASIC> list' 'BASIC>' '20 data 3,"go:4"' '25 read n,s$:gosub 40:goto 35' \
    '30 rem :goto 99' '35 if n=3 then 45' '40 stop:print s$+"!":return' '45 restore 20:read n:print n'
expect_lines 10 'BASIC> run' 'BASIC>' 'Stopped in 40'
expect_lines 12 'BASIC> cont' 'BASIC>' 'changed!' 3
expect_lines 14 'BASIC> if word$="go:4" then print 9' 'BASIC>' 9
expect_lines 15 'BASIC> read missing' 'BASIC>' '? Out of DATA'
expect_lines 17 'BASIC> renum' 'BASIC>' '? No such line'
expect 18 'BASIC> list' '.[0] == "20 data 3,\"go:4\"" and .[6] == "50 goto 99"'

start arrays
cmd 'basic' 20000000
cmd 'dim score(2):score(2)=99'
cmd 'score(3)=1'
cmd 'print ScOrE(2)'
cmd 'dim score(3)'
cmd '10 input player$:print player$'
cmd 'run'
push $((0x01010029))
clocks 1500000
screen
cmd 'cont'
cmd 'Ada Lovelace'
cmd 'if 0 then print 1:print 2'
cmd 'dim a(512)'
cmd '10 data 17'
cmd 'read text$'
cmd 'read age:print age'
finish

expect_lines 3 'BASIC> score(3)=1' 'BASIC>' '? Subscript out of range'
expect_lines 4 'BASIC> print ScOrE(2)' 'BASIC>' 99
expect_lines 5 'BASIC> dim score(3)' 'BASIC>' '? Name already in use'
expect_lines 8 'BASIC> run' 'BASIC>' '?' '? Break in 10'
expect_lines 10 '? Ada Lovelace' 'BASIC>' 'Ada Lovelace'
expect_lines 11 'BASIC> if 0 then print 1:print 2' 'BASIC>'
expect_lines 12 'BASIC> dim a(512)' 'BASIC>' '? Invalid array bound'
expect_lines 14 'BASIC> read text$' 'BASIC>' '? Expected quoted string'
expect_lines 15 'BASIC> read age:print age' 'BASIC>' 17

start procedures
cmd 'run /demo/walk.bas' 90000000
cmd 'basic' 25000000
cmd '10 x=77:proc dive(3):print x'
cmd '20 def proc dive(n)'
cmd '30 local x:x=n*n'
cmd '40 if n=1 then stop'
cmd '50 if n>1 then proc dive(n-1)'
cmd '60 print n,x'
cmd '70 endproc'
cmd 'run' 6000000
cmd 'print n,x'
cmd 'x=42'
cmd 'cont' 5000000
cmd 'proc dive(2,3)'
cmd 'new'
cmd '10 def proc show(s$,x)'
cmd '20 local a$:a$=s$+\"!\"'
cmd '30 print a$,x'
cmd '40 endproc'
cmd 'proc show(\"Ada\",6*7)'
cmd 'print a$'
cmd '50 def proc other'
cmd 'run'
finish

expect_lines 1 '/> run /demo/walk.bas' '/>' '#######' '#S**# #' '#.#*# #' '#.#***#' \
    '#.###*#' '#...#E#' '#######' 'Start 1,1' 'Route cells 9' 'exit 0'
expect_lines 10 'BASIC> run' 'BASIC>' 'Stopped in 40'
expect_lines 11 'BASIC> print n,x' 'BASIC>' '1 1'
expect_lines 13 'BASIC> cont' 'BASIC>' '1 42' '2 4' '3 9' 77
expect_lines 14 'BASIC> proc dive(2,3)' 'BASIC>' '? Wrong argument count'
expect_lines 20 'BASIC> proc show("Ada",6*7)' 'BASIC>' 'Ada! 42'
expect_lines 21 'BASIC> print a$' 'BASIC>' ''
expect_lines 23 'BASIC> run' 'BASIC>' '? Missing ENDPROC in 50'

start functions
cmd 'basic' 25000000
cmd '10 def fn fact(n)'
cmd '20 if n<=1 then =1'
cmd '30 =n*fn fact(n-1)'
cmd '40 endfn'
cmd '50 def fn add(x,y)=x+y'
cmd '60 n=88:print fn fact(6),n'
cmd 'run' 6000000
cmd 'print fn add(1,fn fact(4))' 4000000
cmd 'print fn fact(11)' 7000000
cmd 'print n'
cmd '30 =((fn fact(n-1)))'
cmd '60 print fn fact(10)'
cmd 'run' 7000000
cmd 'print fn add(40,2)'
cmd 'new'
cmd '10 x=91:proc bad'
cmd '20 def proc bad'
cmd '30 local x:x=1/0'
cmd '40 endproc'
cmd 'run' 3000000
cmd 'print x'
finish

expect_lines 8 'BASIC> run' 'BASIC>' '720 88'
expect_lines 9 'BASIC> print fn add(1,fn fact(4))' 'BASIC>' 25
expect_lines 10 'BASIC> print fn fact(11)' 'BASIC>' '? Function stack full'
expect_lines 11 'BASIC> print n' 'BASIC>' 88
expect_lines 14 'BASIC> run' 'BASIC>' '? Expression too deep in 30'
expect_lines 15 'BASIC> print fn add(40,2)' 'BASIC>' 42
expect_lines 21 'BASIC> run' 'BASIC>' '? Division by zero in 30'
expect_lines 22 'BASIC> print x' 'BASIC>' 91

start labels
cmd 'basic' 25000000
cmd '10 goto @begin'
cmd '20 @inc:x=x+1:return'
cmd '30 @BEGIN:while x<3'
cmd '40 gosub @inc:wend'
cmd '50 repeat:x=x-1:until x=1'
cmd '60 if x=1 then @done'
cmd '70 x=99'
cmd '80 @done:print x'
cmd 'renum 100,5' 4000000
cmd 'run' 7000000
cmd '145 @Done'
cmd 'run' 3000000
cmd '145 goto @nowhere'
cmd 'run' 7000000
cmd 'new'
cmd '10 while 0:while 1'
cmd '20 print 1/0:wend:endwhile'
cmd '30 repeat:print 42:until 1'
cmd 'run' 3000000
cmd '30 until 1'
cmd 'run' 3000000
finish

expect_lines 11 'BASIC> run' 'BASIC>' 1
expect_lines 13 'BASIC> run' 'BASIC>' '? Duplicate definition in 145'
expect_lines 15 'BASIC> run' 'BASIC>' 1 '? Unknown label in 145'
expect_lines 20 'BASIC> run' 'BASIC>' 42
expect_lines 22 'BASIC> run' 'BASIC>' '? UNTIL without REPEAT in 30'

echo "basic: all tests passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
