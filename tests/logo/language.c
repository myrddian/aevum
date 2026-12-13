/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "lessons.h"
#include "logo.h"
#include "targets.h"
#include <assert.h>
#include <stdio.h>

static World state;
static Space heap;
static Sheet page;
static char output[2048];
static int moves, notes;
char answer[LINE];
int key_count;

void say(const char *s, bool newline)
{
    assert(strlen(output) + strlen(s) + 2 < sizeof output);
    strcat(output, s);
    if (newline) {
        strcat(output, "\n");
    }
}

void label(const char *s)
{
    say(s, true);
}

void sound(int pitch, bool note)
{
    assert(note && pitch > 0);
    notes++;
}

void silence(void)
{
}

void request_file(bool load, const char *name)
{
    (void)load;
    (void)name;
    assert(false);
}

int read_key(void)
{
    return 0;
}

static void drive(void)
{
    for (int i = 0; vm.depth && !vm.paused; i++) {
        assert(i < 1000000);
        if (motion.kind) {
            if (motion.kind == WALK) {
                moves++;
            }
            move_step(100000);
        } else if (vm.waiting) {
            strcpy(answer, "Ada");
            resume_read();
        } else if (vm.delay) {
            vm.delay = 0;
        } else {
            advance();
        }
    }
}

static void run(const char *s, const char *expected)
{
    output[0] = 0;
    execute(s, true, false);
    drive();
    if (vm.error[0] || strcmp(output, expected)) {
        fprintf(stderr, "%s\nError %s, output %s\n", s, vm.error, output);
        assert(false);
    }
}

static void rejected(const char *s)
{
    execute(s, true, false);
    drive();
    assert(vm.error[0] && !vm.depth);
}

static void values(void)
{
    run("print 10 + 2 * 3 print sum 2 3 * 4 print (sum 2 3) * 4", "16\n14\n20\n");
    run("pr 1 / 3 * 3 pr -1.2345 + 0 pr (sum 1 2 3)", "0.999\n-1.235\n6\n");
    run("pr sqrt 4 pr sin 30 pr cos 90 pr 2000000 / 1000000", "2\n0.5\n0\n2\n");
    run("pr modulo -7 3 pr remainder -7 3 pr power 2 -3", "2\n-1\n0.125\n");
    run("pr word \"Ada \"L pr count \"007 show bf [A B [C]]", "AdaL\n3\n[B [C]]\n");
    run("pr first [[A B] C] show first [[A B] C]", "A B\n[A B]\n");
    run("show list [A B] [] pr item 2 \"abc pr member? \"A [a b]", "[[A B] []]\nb\nTRUE\n");
    run("pr equal? [A [01]] [a [1]] show runresult [sum 5 6]", "TRUE\n[11]\n");
    run("pr reduce \"sum [1 2 3 4] pr apply \"sum [8 9]", "10\n17\n");
    run("make \"a ask [Your name?] label :a", "Your name?\nAda\n");
    run("play [[60 12] [REST 6] [64 12]]", "");
    assert(notes == 2);
    rejected("pr 2147483.647 + 0.001");
    rejected("pr 20000 * 20000");
    rejected("fd 2 / 0");
    rejected("item 0 [x]");
    rejected("fd [x]");
    rejected("print (1 + 2");
    rejected("repeat 4 [fd 1");
    rejected("make \"x 1 ]");
}

static void procedures(void)
{
    run("to double :x\n output :x * 2\nend\n"
        "to big :x\n output :x > 2\nend\n"
        "pr map \"double [1 2 3] pr filter \"big [1 2 3 4]",
        "2 4 6\n3 4\n");
    run("to total :xs\n if empty? :xs [op 0]\n"
        " op (first :xs) + total bf :xs\nend\npr total [1 2 3 4]",
        "10\n");
    run("make \"x 7\nto caller :x\n helper pr :x\nend\n"
        "to helper\nmake \"x 4\nend\ncaller 3 pr :x",
        "4\n7\n");
    run("to withlocal\nlocal \"x make \"x 3 make \"z :x\nend\nwithlocal pr :x pr :z", "7\n3\n");
    run("make \"n 0 while [:n < 5] [make \"n :n + 1] pr :n", "5\n");
    run("repeat 2 [repeat 2 [pr repcount] pr repcount]", "1\n2\n1\n1\n2\n2\n");
    run("ifelse false [fd 1 / 0] [pr \"ok]", "ok\n");
    run("make \"prog [pr double 5] run :prog", "10\n");
    rejected("to double :x :x\nend");
    run("run :prog", "10\n");
    run("to double :x :y\nop :x + :y\nend", "");
    rejected("run :prog");
    run("make \"n 0 repeat 20000 [make \"n :n + 1] pr :n", "20000\n");
    run("pr double 4 5", "9\n");
    rejected("to again\nagain\nend\nagain");
    run("pr :x", "7\n");
}

static void drawing(void)
{
    reset_sheet();
    run("repeat 4 [fd 60 rt 90] show pos pr heading", "[0 0]\n0\n");
    int count = 0;
    for (int i = 0; i < AREA; i++) {
        count += page.ink[i] == 0;
    }
    assert(count == 240);
    run("cs pu setxy 238 0 pd rt 90 fd 4 pr xcor", "-238\n");
    for (int i = 0; i < WIDTH; i++) {
        assert(page.ink[160 * WIDTH + i] == (i < 3 || i >= 478 ? 0 : 7));
    }
    run("cs fence", "");
    rejected("fd 161");
    run("show pos window fd 170 bk 170 show pos", "[0 0]\n[0 0]\n");
    run("cs wrap make \"step [fd 40 rt 120] repeat 3 :step show pos", "[0 0]\n");
    moves = 0;
    run("to tree :size\n if :size < 5 [stop]\n fd :size lt 30 tree :size * 0.7\n"
        " rt 60 tree :size * 0.7 lt 30 bk :size\nend\npu setxy 0 -120 pd tree 60 show pos",
        "[0 -120]\n");
    assert(moves == 255);
    reset_sheet();
    execute("repeat 4 [fd 60 rt 90]", true, true);
    for (int i = 0; i < 8; i++) {
        vm.paused = false;
        drive();
        assert(page.t.angle == ((i + 1) / 2 % 4) * 90000);
        if (!i) {
            assert(page.t.y == 60000);
        }
    }
    assert(!page.t.x && !page.t.y);
    cancel();
    execute("forever []", true, false);
    advance();
    assert(vm.depth);
    cancel();
    run("fd 80 pr ycor", "80\n");
}

static void step_at(const char *src, const char *at)
{
    vm.paused = false;
    vm.assignment = 0;
    drive();
    assert(!vm.error[0] && vm.paused);
    assert((vm.location & 65535u) == (unsigned)(strstr(src, at) - src));
    collect();
}

static void debugger(void)
{
    fresh(world, world->space);
    reset_sheet();
    const char *s = "MAKE \"SIDE 20\nREPEAT 4 [FD :SIDE RT 90 MAKE \"SIDE :SIDE + 10]";
    execute(s, false, true);
    step_at(s, "MAKE");
    assert(vm.assignment == 1 && !*vm.before && vm.width == 4);
    assert((vm.location & 0xffff0000u) == world->program);
    step_at(s, "FD");
    assert(!vm.assignment && vm.width == 2 && page.t.y == 20000);
    step_at(s, "RT");
    step_at(s, "MAKE \"SIDE :SIDE");
    assert(vm.assignment == 1 && !strcmp(vm.before, "20"));
    assert(!strcmp(text_of(world->vars[0].value), "30"));
    cancel();

    const char *proc = "TO GROW :SIDE\nREPEAT 3 [REPEAT 1 [MAKE \"SIDE :SIDE + 1] FD :SIDE]\nEND";
    execute(proc, false, false);
    drive();
    execute("GROW 6", true, true);
    step_at(proc, "MAKE");
    assert(vm.origin != world->program && (vm.location & 0xffff0000u) == world->program);
    assert(vm.assignment == 2 && vm.globals == 1 && !strcmp(vm.before, "6"));
    char name[24];
    int i, n;
    assert(watch_context(name, sizeof name, &i, &n) == 1 && !strcmp(name, "GROW"));
    assert(i == 1 && n == 1);
    step_at(proc, "FD");
    assert(watch_context(name, sizeof name, &i, &n) == 1 && i == 1 && n == 3);
    cancel();
    assert(world->bindings == 1 && !strcmp(text_of(world->vars[0].value), "30"));
    run("MAKE \"NOTES [A [B C] D]", "");
    Value v = world->vars[1].value;
    int used = world->space->used;
    preview_value(name, sizeof name, v);
    assert(!strcmp(name, "[A [B C] D]"));
    preview_value(name, 8, v);
    assert(!strcmp(name, "[A [...") && !vm.error[0] && world->space->used == used);
}

static void book(void)
{
    for (int i = 0; i < LESSONS; i++) {
        /* Leave room on the right for the 96-pixel illustration. */
        int rows = 0, columns = 0;
        for (const char *p = example[i]; *p; p++) {
            if (*p == '\n') {
                rows++;
                columns = 0;
            } else {
                columns++;
                assert(columns <= 42);
            }
        }
        assert(rows <= 12 && columns == 0);
        fresh(world, world->space);
        reset_sheet();
        output[0] = 0;
        moves = 0;
        execute(example[i], false, false);
        drive();
        if (vm.error[0]) {
            fprintf(stderr, "%s: %s\n", lesson_title[i], vm.error);
        }
        assert(!vm.error[0]);
        if (i == 6) {
            assert(strstr(output, "Ada"));
        } else {
            assert(moves > 0);
        }
        if (i == 9) {
            assert(moves == 255 && page.t.y == -120000);
        }
    }
}

static void challenges(void)
{
    for (int i = 0; i < CHALLENGES; i++) {
        fresh(world, world->space);
        reset_sheet();
        set_target(i);
        assert(total > 0 && total < 800 && check_target() == EMPTY);
        run(games[i].example, "");
        assert(check_target() == ON_TARGET && hits == total);
        run("pd setxy -60 0", "");
        assert(check_target() == EXTRA_INK);
    }
    set_target(0);
    reset_sheet();
    run("pu fd 60", "");
    assert(check_target() == EMPTY);
    run("pd bk 25", "");
    assert(check_target() == PARTIAL);
    run("bk 35", "");
    assert(check_target() == ON_TARGET);
    run("setbg 0", "");
    assert(check_target() == WRONG_COLOUR);
    reset_sheet();
    set_target(5);
    run("repeat 4 [fd 40 rt 90] repeat 4 [fd 80 rt 90]", "");
    assert(check_target() == WRONG_COLOUR);
}

int main(void)
{
    world = &state;
    sheet = &page;
    fresh(world, &heap);
    speed = 2;
    reset_sheet();
    values();
    procedures();
    drawing();
    debugger();
    book();
    challenges();
    puts("Logo language, collection, lists, recursion, debugger, motion, ten lessons and six "
         "challenges "
         "passed");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
