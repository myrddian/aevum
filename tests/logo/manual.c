/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "manual.h"
#include "logo.h"
#include "words.h"
#include <assert.h>
#include <stdio.h>

#define WORDS_CHAPTER 12 /* counting from zero */
#define TICK 55          /* milliseconds between two moves of the turtle */
#define LONGEST 7500     /* milliseconds that one example may take */

static World state;
static Space heap;
static Sheet page;
static char manual[SOURCE + 1];
static int lines, sounds, labels, time_used, longest;
char answer[LINE];
int key_count;

void say(const char *s, bool newline)
{
    for (; *s; s++) {
        lines += *s == '\n';
    }
    lines += newline;
}

void label(const char *s)
{
    assert(240 + pixel(page.t.x) + 8 * (int)strlen(s) <= WIDTH);
    labels++;
}

void sound(int pitch, bool note)
{
    assert(note ? pitch > 20 && pitch < 109 : pitch > 60 && pitch < 5000);
    sounds++;
}

void silence(void)
{
}

/* SAVE and LOAD do not work on practice paper. */
void request_file(bool load, const char *name)
{
    (void)load;
    (void)name;
    assert(false);
}

int read_key(void)
{
    key_count--;
    return 'A';
}

/* Every question gets the answer 5, which is a number, a word and a list of one. */
static void drive(void)
{
    while (vm.depth) {
        assert(time_used <= LONGEST);
        if (motion.kind) {
            assert(motion.kind == TURN || (motion.target_x >= -240000 && motion.target_x < 240000));
            assert(motion.kind == TURN || (motion.target_y > -160000 && motion.target_y <= 160000));
            move_step(15); /* the speed that Logo starts with */
            time_used += TICK;
        } else if (vm.waiting) {
            strcpy(answer, "5");
            resume_read();
        } else if (vm.delay) {
            time_used += vm.delay;
            vm.delay = 0;
        } else {
            advance();
        }
    }
}

/* A run that never ends by itself, for long enough to meet any error. */
static void drive_forever(void)
{
    for (int i = 0; i < 200; i++) {
        assert(vm.depth);
        advance();
        if (motion.kind) {
            move_step(15);
        }
    }
    cancel();
}

static void run_code(int number, const char *code, bool prompt, int angle)
{
    fresh(world, world->space);
    reset_sheet();
    page.t.angle = angle;
    changed = false;
    lines = sounds = labels = time_used = 0;
    key_count = 1;
    mouse_x = 60;
    mouse_y = 40;
    button = true;
    execute(code, prompt, false);
    if (strncmp(code, "FOREVER", 7)) {
        drive();
    } else {
        drive_forever();
    }
    if (vm.error[0] || lines > 2) {
        fprintf(stderr, "Page %d: %s, %d lines\n%s", number, vm.error, lines, code);
    }
    assert(!vm.error[0]);
    longest = time_used > longest ? time_used : longest;
    assert(lines <= 2); /* what fits under the drawing */
}

static void run_example(int number, const char *code)
{
    run_code(number, code, false, 0);
    assert(changed || sounds || labels || lines);
}

/* The rules for the file itself: what fits on the screen, and nothing that needs another font. */
static void file_fits(void)
{
    int column = 0, rows = 0;
    assert(!strncmp(manual, "= ", 2));
    for (const char *s = manual; *s; s++) {
        if (!column) {
            bool chapter = !strncmp(s, "= ", 2), next = !strncmp(s, "-\n", 2);
            rows = chapter || next ? 0 : rows + 1;
            assert(rows <= 16);
        }
        if (*s == '\n') {
            assert(!column || s[-1] != ' ');
            column = 0;
            continue;
        }
        assert(*s >= 32 && *s < 127);
        assert(++column <= 56);
    }
    assert(!column);
    assert(!strstr(manual, "lick"));
}

static void parts(void)
{
    static const char sample[] = "= One\nHello\n\n    FD 1\n      RT 2\n-\nNext\n\n"
                                 "= Two\n    BK 3\n\n= Three\nEnd";
    char body[32], code[32], title[8];
    assert(manual_chapters(sample) == 3 && manual_pages(sample) == 4);
    assert(manual_chapter_page(sample, 0) == 0 && manual_chapter_page(sample, 1) == 2);
    assert(manual_chapter_page(sample, 2) == 3 && manual_chapter_page(sample, 3) == -1);
    assert(manual_page(sample, 0, body, sizeof body, code, sizeof code));
    assert(!strcmp(body, "Hello\n\n") && !strcmp(code, "FD 1\n  RT 2\n"));
    assert(manual_page(sample, 1, body, sizeof body, code, sizeof code));
    assert(!strcmp(body, "Next\n\n") && !*code);
    assert(manual_page(sample, 2, body, sizeof body, code, sizeof code));
    assert(!*body && !strcmp(code, "BK 3\n"));
    assert(manual_page(sample, 3, body, sizeof body, code, sizeof code));
    assert(!strcmp(body, "End\n") && !*code);
    assert(!manual_page(sample, 4, body, sizeof body, code, sizeof code));
    assert(!manual_page(sample, -1, body, sizeof body, code, sizeof code));
    assert(!*body && !*code);
    manual_title(sample, 1, title, sizeof title);
    assert(!strcmp(title, "Two"));
    manual_title(sample, 2, title, 4);
    assert(!strcmp(title, "Thr"));

    /* What does not fit is left out, and nothing is written past the end. */
    memset(body, '#', sizeof body);
    memset(code, '#', sizeof code);
    assert(!manual_page(sample, 0, body, 4, code, sizeof code));
    assert(strlen(body) < 4 && body[4] == '#' && !*code);
    memset(code, '#', sizeof code);
    assert(!manual_page(sample, 0, body, sizeof body, code, 7));
    assert(!strcmp(body, "Hello\n\n") && !*code && code[7] == '#');
    assert(!manual_chapters("") && !manual_pages("") && !manual_chapters("No chapters\n-\nhere\n"));
    assert(!manual_page("Before\n= One\nText\n", 1, body, sizeof body, code, sizeof code));
}

static int count_lines(const char *s)
{
    int count = 0;
    for (; *s; s++) {
        count += *s == '\n';
    }
    return count;
}

/* A page of so many lines of text and then so many of example, each as wide as asked. */
static bool made_page(int text, int example, int wide)
{
    static char made[SOURCE + 1];
    char body[MANUAL_TEXT], code[MANUAL_TEXT];
    strcpy(made, "= One\n");
    for (int i = 0; i < text + example; i++) {
        char *end = made + strlen(made);
        memset(end, 'x', wide);
        strcpy(end + wide, "\n");
        if (i >= text) {
            memset(end, ' ', 4);
        }
    }
    strcat(made, "-\nNext\n");
    bool fits = manual_page(made, 0, body, sizeof body, code, sizeof code);
    assert(count_lines(body) + count_lines(code) <= MANUAL_ROWS);
    assert(!*body || strcspn(body, "\n") <= MANUAL_COLUMNS);
    assert(fits || !*code); /* nobody tries half a program */
    assert(manual_page(made, 1, body, sizeof body, code, sizeof code) && !strcmp(body, "Next\n"));
    return fits;
}

static void long_pages(void)
{
    assert(made_page(16, 0, 56) && made_page(0, 16, 56) && made_page(10, 6, 4));
    assert(!made_page(17, 0, 1) && !made_page(0, 17, 4) && !made_page(10, 7, 4));
    assert(!made_page(0, 900, 4) && !made_page(400, 0, 0));
    assert(!made_page(1, 0, 57) && !made_page(0, 1, 57) && !made_page(1, 1, 300));
}

/* An example comes last on its page, after an empty line, so it stands apart from the text. */
static void pages(void)
{
    int examples = 0, count = manual_pages(manual);
    char body[MANUAL_TEXT], code[MANUAL_TEXT];
    assert(manual_chapters(manual) == 14);
    for (int i = 0; i < count; i++) {
        assert(manual_page(manual, i, body, sizeof body, code, sizeof code));
        assert(*body && *body != '\n');
        if (!*code) {
            continue;
        }
        int n = strlen(body);
        if (n < 2 || body[n - 2] != '\n') {
            fprintf(stderr, "Page %d: part the example from this text\n%s", i, body);
        }
        assert(n > 1 && body[n - 1] == '\n' && body[n - 2] == '\n');
        const char *at = strstr(manual, body);
        assert(at && !strncmp(at + n, "    ", 4));
        run_example(i, code);
        examples++;
    }
    assert(examples >= 14);
    printf("%d pages, %d examples, the longest takes %d ms\n", count, examples, longest);
}

/* "Try" comes before something to type at the prompt, and nothing else in the chapter looks so. */
static void every_offer(void)
{
    int offers = 0, to = manual_chapter_page(manual, WORDS_CHAPTER + 1);
    for (int i = manual_chapter_page(manual, WORDS_CHAPTER) + 1; i < to; i++) {
        char body[MANUAL_TEXT], code[MANUAL_TEXT];
        assert(manual_page(manual, i, body, sizeof body, code, sizeof code) && !*code);
        for (char *s = body, *end; *s; s = end + 1) {
            end = strchr(s, '\n');
            *end = 0;
            char *offer = strstr(s, " Try ");
            if (offer) {
                assert(offer[-1] == '.' || offer[-1] == '?' || offer == s + 2);
                *offer = 0;
                run_code(i, offer + 5, true, 0);
                run_code(i, offer + 5, true, 90000); /* as an earlier line can leave the turtle */
                offers++;
            }
            bool code_left = strpbrk(s, "\"") || (strchr(s, '[') && !strstr(s, "[ ]"));
            if (code_left) {
                fprintf(stderr, "Page %d looks like something to type: %s\n", i, s);
            }
            assert(!code_left);
        }
    }
    assert(offers > 80);
}

static void every_word(void)
{
    int from = manual_chapter_page(manual, WORDS_CHAPTER);
    int to = manual_chapter_page(manual, WORDS_CHAPTER + 1);
    for (int op = 1; op < L_END; op++) {
        const char *name = spelling(op);
        int n = strlen(name), found = 0;
        for (int i = from; i < to; i++) {
            char body[MANUAL_TEXT], code[MANUAL_TEXT];
            assert(manual_page(manual, i, body, sizeof body, code, sizeof code));
            for (char *s = body; *s; s = strchr(s, '\n') + 1) {
                if (strncmp(s, name, n) || (s[n] != ':' && strncmp(s + n, " or ", 4))) {
                    continue;
                }
                found++;
                char *end = strchr(s + n, ':');
                assert(end && end[1] == ' ' && end[2] != '\n');
                if (s[n] != ':') { /* a short name follows */
                    *end = 0;
                    assert(primitive(s + n + 4) == op);
                    *end = ':';
                }
            }
        }
        if (found != 1) {
            fprintf(stderr, "%s is in chapter 13 %d times\n", name, found);
        }
        assert(found == 1);
    }
}

int main(void)
{
    FILE *file = fopen("system/help/LOGOBOOK.TXT", "rb");
    assert(file);
    size_t size = fread(manual, 1, SOURCE, file);
    fclose(file);
    assert(size && size < SOURCE);
    world = &state;
    sheet = &page;
    fresh(world, &heap);
    parts();
    long_pages();
    file_fits();
    pages();
    every_word();
    every_offer();
    puts("Logo manual passed");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
