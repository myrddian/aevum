/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

/* Build tiny illustrations directly from the bundled Logo source. The guest
 * evaluates that same source again when a child selects Try it. */
#include "lessons.h"
#include "logo.h"
#include <stdio.h>

static Sheet drawing;
static Space storage;
static World context;
char answer[LINE];
int key_count;

void label(const char *text)
{
    (void)text;
}

void say(const char *text, bool newline)
{
    (void)text;
    (void)newline;
}

void sound(int pitch, bool note)
{
    (void)pitch;
    (void)note;
}

void silence(void)
{
}

void request_file(bool load, const char *name)
{
    (void)load;
    (void)name;
    fail("A book example must not use files.");
}

int read_key(void)
{
    return 0;
}

static bool draw(int i)
{
    fresh(world, world->space);
    reset_sheet();
    execute(example[i], false, false);
    for (int j = 0; j < 50000 && vm.depth; j++) {
        vm.delay = 0;
        if (vm.waiting) {
            strcpy(answer, "Ada");
            resume_read();
        } else if (motion.kind) {
            move_step(4096);
        } else {
            advance();
        }
    }
    if (vm.depth || vm.error[0]) {
        fprintf(stderr, "Lesson %d failed: %s\n", i + 1, vm.error);
        return false;
    }
    return true;
}

static int picture(int start)
{
    int low = WIDTH, high = 0, top = PAPER, bottom = 0;
    for (int i = 0; i < AREA; i++) {
        if (sheet->ink[i] == 7) {
            continue;
        }
        int x = i % WIDTH, y = i / WIDTH;
        if (x < low) {
            low = x;
        }
        if (x > high) {
            high = x;
        }
        if (y < top) {
            top = y;
        }
        if (y > bottom) {
            bottom = y;
        }
    }
    if (low > high) {
        return start;
    }
    int span = high - low > bottom - top ? high - low : bottom - top;
    uint8_t pixels[96 * 96] = {0};
    for (int y = top; y <= bottom; y++) {
        for (int x = low; x <= high; x++) {
            int ink = sheet->ink[y * WIDTH + x];
            if (ink == 7) {
                continue;
            }
            int u = 48 + (2 * x - high - low) * 42 / (span + 1);
            int v = 48 + (2 * y - top - bottom) * 42 / (span + 1);
            pixels[v * 96 + u] = ink + 1;
        }
    }
    for (int i = 0; i < 96 * 96; i++) {
        if (pixels[i]) {
            printf("%d,\n", i * 16 + pixels[i] - 1);
            start++;
        }
    }
    return start;
}

int main(void)
{
    int offsets[LESSONS + 1] = {0};
    world = &context;
    world->space = &storage;
    sheet = &drawing;
    speed = 2;
    puts("static const int art[]={");
    for (int i = 0; i < LESSONS; i++) {
        if (!draw(i)) {
            return 1;
        }
        offsets[i + 1] = picture(offsets[i]);
    }
    puts("};\nstatic const int offsets[]={");
    for (int i = 0; i <= LESSONS; i++) {
        printf("%d,\n", offsets[i]);
    }
    puts("};");
    return ferror(stdout) ? 1 : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
