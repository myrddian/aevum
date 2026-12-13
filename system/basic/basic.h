/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_BASIC_H
#define CONS32_BASIC_H

#include <stdbool.h>
#include <stdint.h>

#define NAME_SIZE 33
#define MAX_PARAMS 8
#define MAX_FRAMES 32
#define MAX_LINES 256
#define MAX_TEXT 160
#define MAX_NUMBER 65535
#define MAX_INPUT (MAX_TEXT + 6)

typedef struct {
    int number;
    char text[MAX_TEXT + 1];
} Line;

typedef struct {
    int count;
    Line lines[MAX_LINES];
} Program;

typedef struct {
    const char *at;
    const char *error;
} Parser;

typedef struct {
    int line;
    int offset;
} Position;

typedef struct {
    int number;
    char text[MAX_INPUT + 1];
} Cell;

typedef enum { LABEL, PROCEDURE, FUNCTION } DefinitionKind;

typedef struct {
    char name[NAME_SIZE];
    DefinitionKind kind;
    int line;
    int end;
    int count;
    char params[MAX_PARAMS][NAME_SIZE];
    const char *formula;
} Definition;

void invalidate_index(void);
bool index_program(Parser *p, int *line);
const Definition *definition(Parser *p, DefinitionKind kind);
int skip_definition(int line);
void identifier(Parser *p, char *name);
void clear_scopes(void);
void enter_scope(void);
void leave_scope(void);
Cell *local_cell(Parser *p, const char *name);
void locals(Parser *p);
const Definition *call_routine(Parser *p, DefinitionKind kind);
int function_value(Parser *p);
void clear_values(void);
bool string_start(Parser *p);
Cell *reference(Parser *p);
void dimension(Parser *p);
void string_literal(Parser *p, char *out);
void string_expression(Parser *p, char *out);
int condition(Parser *p);
int argument(Parser *p);
int literal(Parser *p);
void seed_random(unsigned seed);

extern Program program;
extern Program incoming;
int number_text(int n, char *out);
const char *split_statement(const char *text, char *out);
void fetch(Position *pos, char *out);
void renumber(Parser *p);
void read_data(Parser *p);
void restore_data(int line);
void changed(void);
void reset(void);
void immediate(Parser *p);
void resume(Parser *p);

void fail(Parser *p, const char *message);
char peek(Parser *p);
bool take(Parser *p, char token);
bool keyword(Parser *p, const char *word);
bool finished(Parser *p);
bool digit(char c);
int line_number(Parser *p);
char upper(char c);
bool letter(char c);
int expression(Parser *p);

int locate(const Program *code, int number);
void edit(Program *code, Parser *p);
bool load(const char *path);
bool save(const char *path);

bool interrupted(void);
bool read_line(char *line, const char **error);
void simple_statement(Parser *p);
int target_line(Parser *p);
bool run(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
