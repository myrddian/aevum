/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "basic.h"

#include <cons32.h>
#include <kernel.h>
#include <string.h>

static void file_command(Parser *p, bool writing)
{
    char path[MAX_INPUT + 1];
    bool quoted = take(p, '"');
    const char *start = p->at;
    while (*p->at && (quoted ? *p->at != '"' : *p->at != ' ')) {
        p->at++;
    }
    int length = p->at - start;
    if (!length || (quoted && !take(p, '"'))) {
        fail(p, "Expected file name");
        return;
    }
    if (finished(p)) {
        memcpy(path, start, length);
        path[length] = 0;
        if (writing) {
            save(path);
        } else if (load(path)) {
            reset();
        }
    }
}

static bool command(Parser *p)
{
    if (!peek(p)) {
        return true;
    }
    if (digit(*p->at)) {
        edit(&program, p);
        if (!p->error) {
            changed();
        }
    } else if (keyword(p, "CONT")) {
        resume(p);
    } else if (keyword(p, "RENUM")) {
        renumber(p);
    } else if (keyword(p, "QUIT") || keyword(p, "BYE")) {
        return !finished(p);
    } else if (keyword(p, "LIST")) {
        if (finished(p)) {
            for (int i = 0; i < program.count; i++) {
                Print("%d %s\n", program.lines[i].number, program.lines[i].text);
            }
        }
    } else if (keyword(p, "RUN")) {
        if (finished(p)) {
            run();
        }
    } else if (keyword(p, "NEW")) {
        if (finished(p)) {
            program.count = 0;
            reset();
        }
    } else if (keyword(p, "LOAD")) {
        file_command(p, false);
    } else if (keyword(p, "SAVE")) {
        file_command(p, true);
    } else if (keyword(p, "HELP")) {
        cons32_puts(
            "Enter numbered lines, or just a number to delete. Try:\n"
            "10 FOR I = 1 TO 5\n20 PRINT I; \" squared is \"; I*I\n30 NEXT I\nRUN\n"
            "LIST  RUN  CONT  RENUM  NEW  LOAD file  SAVE file  QUIT   Esc breaks a run.\n"
            "PRINT  LET  INPUT  IF THEN  GOTO  GOSUB  RETURN  FOR TO STEP  NEXT  REM  END\n"
            "DIM  DATA  READ  RESTORE  RND  RANDOMIZE  STOP   Try LOAD \"/DEMO/DEAL.BAS\"\n"
            "DEF PROC  ENDPROC  DEF FN  ENDFN  LOCAL  @label  WHILE  WEND  REPEAT  UNTIL\n"
            "Try LOAD \"/DEMO/WALK.BAS\" then RUN to explore a maze recursively.\n"
            "SCREEN  COPPER  RAINBOW  SPRITE  POSITION  KEY  JOY  FLIP  MUSIC  SOUND\n"
            "LOAD \"/DEMO/FLIGHT.BAS\" then RUN. Arrows steer, Space fires, Enter lands.\n");
    } else {
        immediate(p);
    }
    return true;
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        return load(argv[1]) && run() ? 0 : 1;
    }
    if (argc > 2) {
        Print("usage: basic [FILE.BAS]\n");
        return 1;
    }
    reset();
    bool interactive = !PipeInput();
    if (interactive) {
        cons32_puts("CONS-32 BASIC   Type HELP for examples or QUIT to exit.\n");
    }
    for (;;) {
        char line[MAX_INPUT + 1];
        if (interactive) {
            cons32_puts("BASIC> ");
        }
        const char *error;
        if (!read_line(line, &error)) {
            return 0;
        }
        Parser p = {line, error};
        if (!error && !command(&p)) {
            return 0;
        }
        if (p.error) {
            Print("? %s\n", p.error);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
