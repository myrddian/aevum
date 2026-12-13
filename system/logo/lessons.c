/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "lessons.h"

const char *lesson_title[LESSONS] = {"Meet your turtle", "Turn a corner",    "A trail of dashes",
                                     "Teach a new word", "Flower garden",    "Growing spiral",
                                     "Talking pictures", "Turtle orchestra", "A list is a program",
                                     "A tree grows"};

const char *question[LESSONS] = {"Which way is its nose pointing?",
                                 "Can you predict the next turn?",
                                 "Which number changes the gaps?",
                                 "Can one word draw two sizes?",
                                 "Why divide 360 by the number of petals?",
                                 "Press Step. How does SIDE grow?",
                                 "Can you greet a friend?",
                                 "Can you hear the three sides?",
                                 "What if TURN says LT instead?",
                                 "How does it find the way back?"};

const char *example[LESSONS] = {
    "FD 60\nBK 20\n",
    "REPEAT 4 [FD 60 RT 90]\n",
    "REPEAT 8 [PD FD 6 PU FD 10]\n",
    "TO SQUARE :SIDE\n  REPEAT 4 [FD :SIDE RT 90]\nEND\nSQUARE 35\nSQUARE 70\n",
    "TO SQUARE :SIDE\n  REPEAT 4 [FD :SIDE RT 90]\nEND\n"
    "TO FLOWER :N :SIDE\n  REPEAT :N [SQUARE :SIDE RT 360 / :N]\nEND\nSETPC 3\nFLOWER 12 60\n",
    "MAKE \"SIDE 20\nREPEAT 36 [\n  SETPC MODULO REPCOUNT 6\n  FD :SIDE\n  RT 91\n"
    "  MAKE \"SIDE :SIDE + 4\n]\n",
    "MAKE \"WHO ASK [Your name?]\nLABEL :WHO\n",
    "TO CHIME :N\n  NOTE :N 18\n  FD 80 RT 120\nEND\nFOREACH \"CHIME [60 64 67]\n",
    "MAKE \"TURN [RT 90]\nREPEAT 4 [FD 50 RUN :TURN]\n",
    "TO TREE :SIZE\n  IF :SIZE < 5 [STOP]\n  FD :SIZE\n  LT 30\n  TREE :SIZE * 0.7\n"
    "  RT 60\n  TREE :SIZE * 0.7\n  LT 30\n  BK :SIZE\nEND\nPU SETXY 0 -120 PD SETPC 3\nTREE "
    "60\n"};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
