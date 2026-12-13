/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_H
#define LOGO_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define WIDTH 480
#define HEIGHT 448
#define PAPER 320
#define AREA (WIDTH * PAPER)
#define UNIT 1000
#define LIMIT 2147483647
#define SOURCE 32768
#define LINE 512
#define NIL 1
#define CELLS 20000
#define LETTERS 96000
#define ARGS 12
#define CALLS 1536
#define BINDINGS 640
#define PROCS 96

/* Handles 0 and 1 mean no output and the empty list respectively. */
typedef int Value;
typedef struct {
    int first, rest;
    /* List nodes carry a line number. Parsed words carry a source ID and byte offset. */
    uint32_t source;
} Cell;

typedef struct {
    Cell cell[CELLS];
    char text[LETTERS];
    int used, length;
} Space;

typedef struct {
    Value name, args, body;
    int arity, start, end;
} Procedure;

typedef struct {
    Value name, value;
} Binding;

typedef struct {
    int kind, state, op, need, count, floor, index, base, line;
    Value cursor, name, arg[ARGS], out, tail;
} Frame;

typedef struct {
    Space *space;
    Procedure proc[PROCS];
    Binding vars[BINDINGS];
    int procedures, bindings;
    uint32_t seed, program;
} World;

typedef struct {
    Frame stack[CALLS];
    int depth, globals, calls, line, repeat;
    Value result, pc;
    bool prompt, paused, step, boundary;
    int waiting;
    uint32_t delay;
    char error[128], active[40];
    uint32_t origin, location;
    int width, assignment;
    char before[13];
} Engine;

typedef struct {
    int x, y, angle, ink, paper, size, edge, pen;
    bool visible;
} Turtle;

typedef struct {
    Turtle t;
    uint8_t ink[AREA], marks[AREA / 8];
} Sheet;

typedef struct {
    int kind, left, dx, dy, sx, sy, error, x, y, target_x, target_y, turn;
} Motion;

extern World *world;
extern Engine vm;
extern Sheet *sheet;
extern Motion motion;
extern int mouse_x, mouse_y, speed;
extern bool button, dirty, changed;
extern char answer[LINE];
extern int key_count;

void say(const char *text, bool newline);
void mark(int x, int y);
void label(const char *text);
void sound(int pitch, bool note);
void silence(void);
void request_file(bool load, const char *name);
void fail(const char *msg);
void problem(const char *prefix, const char *word);
void copy_text(char *to, const char *from, int cap);
bool same(const char *a, const char *b);
bool valid_name(const char *s);
int upper(int c);
void format(int n, char *out);
int times_ratio(int a, int b, int c);
int plus(int a, int b);
int sine(int angle);
int angle_of(int x);
bool decimal(const char *s, int *n);
int number(Value v);
int integer(Value v);
bool truth(Value v);
Value logical(bool yes);
Value numeric(int n);
Value word(const char *s);
Value pair(Value head, Value tail);
Value first(Value list);
Value rest(Value list);
bool list(Value v);
const char *text_of(Value v);
int length_of(Value v);
void append(Value *head, Value *tail, Value v);
bool equal(Value a, Value b);
const char *display(Value v, bool brackets);
void fresh(World *w, Space *space);
void collect(void);
Value read_code(const char *source);
int source_line(Value code);
void preview_value(char *out, int capacity, Value v);
int watch_context(char *name, int capacity, int *iteration, int *count);
int incomplete(const char *source);
bool install(const char *source, bool replace, Value *program);
int find_proc(Value name);
int variable(const char *name);
void bind(Value name, Value value, bool local);
void execute(const char *source, bool prompt, bool step);
void advance(void);
bool syntax(Value code);
void cancel(void);
void resume_read(void);
void reset_sheet(void);
void move_step(int budget);
void draw_command(Frame *f);
int pixel(int n);
int wrap(int n, int range);
int precedence(Value v);
int primitive(const char *s);
int arity(int op);
const char *spelling(int op);
bool variadic(int op);
Value calculate(Frame *f);
void sequence_op(Frame *f);
void perform(Frame *f);
void logo_io(Frame *f);
void finish(Value v);
void apply_call(Value name, Value args);
int read_key(void);
void invoke(Frame *f);
void child(Frame *f, Value code, int kind);
Frame *push(int kind);
enum { BLOCK, EXPR, CALL, USER, LOOP, EACH, INLINE, TEST, PLAYING };
enum { FREE, ASKING, READING, LETTER };
enum { WRAPPING, FENCED, UNBOUNDED };
enum { WALK = 1, TURN, GO_HOME };
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
