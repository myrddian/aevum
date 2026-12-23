# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Walk through the Book's shelf and manual in Logo, full screen and in a window."""

from pathlib import Path

from logo import key
from logo_keys import EMPTY_PROMPT, PRESS, hint, outlined, run_all, shows
from logo_walk import BARS, DOWN, ENTER, ESC, LEFT, RIGHT, TAB, UP, press, walk, walk_screen

F1 = key(58)
SHELF = ["Examples are programs to try.", "Manual tells what Logo does.", "Word book lists every word.",
         "Back closes the Book."]
CHAPTERS = "Up, Down: choose   Enter: open   Esc: back   Tab: buttons"
TEXT = "Arrows: turn   Enter: next   Esc: back   Tab: buttons"
SAMPLE = "Enter: try it   Arrows: turn   Esc: back   Tab: buttons"
LAST = "Left: turn back   Esc: back   Tab: buttons"
WORDS = "Left, Right: turn page   Esc: back   Tab: buttons"
PAGE = ["Prev goes back a page.", "Next turns the page."]
TRY = "Try it runs this example."
CLOSE = "Back closes this page."


def read_chapters():
    """The lines of each page of each chapter, after its title."""
    found = []
    for line in Path("system/help/LOGOBOOK.TXT").read_text().splitlines():
        if line.startswith("= "):
            found.append((line[2:], [[]]))
        elif line == "-":
            found[-1][1].append([])
        else:
            found[-1][1][-1].append(line)
    return found


BOOK = read_chapters()


def chapter_list(app, chosen):
    """The list is open, with this chapter chosen and its neighbour not."""
    hint(app, CHAPTERS)
    other = chosen - 1 if chosen else 1
    for row, ink in ((chosen, 10), (other, 7)):
        shows(app, 16, 60 + 18 * row, BOOK[row][0], 0, 360, ink=ink)


def page(app, chapter, number):
    """This page is open: its chapter, its place in the chapter and every line of it."""
    title, pages = BOOK[chapter]
    shows(app, 16, 38, title, 0, 360, ink=11)
    shows(app, 400, 38, str(number + 1), 0, 16)
    shows(app, 440, 38, str(len(pages)), 0, 16)
    lines = pages[number]
    for row, line in enumerate(lines):
        if line.startswith("    "):
            shows(app, 48, 58 + 16 * row, line[4:], 0, 416)
        else:  # the box of an example starts in the empty line above it
            boxed = row + 1 < len(lines) and lines[row + 1].startswith("    ")
            shows(app, 16, 58 + 16 * row, line, 0, 456, rows=(0, 12 if boxed else 16))


def open_manual(app, chapter=None):
    app.send(events=F1)
    press(app, RIGHT, SHELF[1] + PRESS)
    press(app, ENTER, CHAPTERS)
    if chapter is not None:  # counted from the chosen one, which is the first at the start
        for _ in range(chapter):
            app.send(events=DOWN)
        app.send(events=ENTER)


def walks_shelf_and_list(app):
    app.send(events=F1)
    walk(app, SHELF + BARS, enter=None)
    app.send(events=ESC)
    app.send(events=F1)
    hint(app, SHELF[0] + PRESS)
    outlined(app, 112, 134, 256, 26, "Examples")
    app.send(events=ESC)
    open_manual(app)
    walk_screen(app, CHAPTERS, [CLOSE] + BARS)


def walks_examples_and_words(app):
    app.send(events=F1)
    app.send(events=ENTER)
    walk_screen(app, SAMPLE, PAGE + [TRY, "Edit lets you change it.", "Keep saves it in your program.",
                                     CLOSE] + BARS)
    app.send(events=ESC)
    app.send(events=RIGHT)
    app.send(events=RIGHT)
    app.send(events=ENTER)
    walk_screen(app, WORDS, PAGE + [CLOSE] + BARS)


def walks_pages(app):
    open_manual(app, 0)
    walk_screen(app, TEXT, [PAGE[1], CLOSE] + BARS)
    press(app, RIGHT, SAMPLE)
    walk_screen(app, SAMPLE, PAGE + [TRY, CLOSE] + BARS)


def walks_last_page(app):
    open_manual(app)
    app.send(events=UP)
    chapter_list(app, 13)
    app.send(events=ENTER)
    pages = len(BOOK[13][1])
    for number in range(pages - 1):
        page(app, 13, number)
        press(app, ENTER, LAST if number == pages - 2 else TEXT)
    walk_screen(app, LAST, [PAGE[0], CLOSE] + BARS)
    for events in (ENTER, RIGHT, DOWN):  # there is nothing after it
        press(app, events, LAST)
        page(app, 13, pages - 1)
    press(app, LEFT, TEXT)
    page(app, 13, pages - 2)


def goes_back_one_step(app):
    for esc in (True, False):
        def back(line, buttons):
            """Press Esc, or the screen's own Back button."""
            if esc:
                app.send(events=ESC)
            else:
                for _ in range(buttons):
                    app.send(events=TAB)
                hint(app, CLOSE + PRESS)
                app.send(events=ENTER)
            hint(app, line)
        open_manual(app, 0)
        page(app, 0, 0)
        back(CHAPTERS, 2)
        chapter_list(app, 0)
        back(SHELF[0] + PRESS, 1)
        press(app, ENTER, SAMPLE)  # the examples, where Enter and the arrows do the same
        back(SHELF[0] + PRESS, 6)
        app.send(events=RIGHT)
        app.send(events=RIGHT)
        press(app, ENTER, WORDS)
        shows(app, 16, 76, "MINUS", 0, 80)
        back(SHELF[0] + PRESS, 3)
        if esc:
            press(app, ESC, EMPTY_PROMPT)
        else:
            for _ in range(3):
                app.send(events=RIGHT)
            hint(app, SHELF[3] + PRESS)
            press(app, ENTER, EMPTY_PROMPT)

    # From an example, the shelf goes back to the example.
    app.send(events=F1)
    app.send(events=ENTER)
    app.send(events=ENTER, clocks=25_000_000)
    app.expect(240, 162, app.base)
    app.send(events=F1)
    press(app, ESC, EMPTY_PROMPT)
    shows(app, 244, 0, "Keep", 44, 124)
    app.expect(240, 162, app.base)
    app.send(events=ESC)
    shows(app, 416, 0, "Learn", 12, 64)


def finds_its_place_again(app):
    open_manual(app, 4)
    page(app, 4, 0)
    press(app, LEFT, TEXT)  # the page before belongs to the chapter before
    page(app, 3, len(BOOK[3][1]) - 1)
    app.send(events=F1)
    hint(app, SHELF[0] + PRESS)
    app.send(events=F1)
    hint(app, EMPTY_PROMPT)
    open_manual(app)
    chapter_list(app, 3)
    press(app, ENTER, TEXT)  # the chapter that was open goes on at its page
    page(app, 3, len(BOOK[3][1]) - 1)
    press(app, ESC, CHAPTERS)
    app.send(events=UP)
    press(app, ENTER, SAMPLE)  # another one starts at its first page
    page(app, 2, 0)
    press(app, RIGHT, SAMPLE)
    press(app, ESC, CHAPTERS)
    app.click(474, 60 + 18 * 2 + 8)
    page(app, 2, 1)
    press(app, ESC, CHAPTERS)
    app.send(events=ESC)
    app.send(events=ENTER)
    press(app, RIGHT, SAMPLE)
    app.send(events=ESC)
    app.send(events=RIGHT)
    app.send(events=RIGHT)
    press(app, ENTER, WORDS)
    app.send(events=RIGHT)
    shows(app, 16, 76, "MODULO", 0, 80)
    app.send(events=ESC)
    press(app, ENTER, SAMPLE)
    shows(app, 48, 44, "Turn a corner", 0, 160)  # the Book's own places stay apart
    app.send(events=ESC)
    app.send(events=RIGHT)
    app.send(events=RIGHT)
    press(app, ENTER, WORDS)
    shows(app, 16, 76, "MODULO", 0, 80)


def mouse_reads_too(app):
    app.click(78, 12)
    app.click(240, 186)
    hint(app, CHAPTERS)
    app.click(474, 60 + 18 * 14 + 2)  # below the last chapter, right of the text
    hint(app, CHAPTERS)
    app.click(474, 60 + 18 * 2 + 8)
    page(app, 2, 0)
    app.click(118, 328)
    page(app, 2, 1)
    app.click(40, 328)
    page(app, 2, 0)
    app.click(290, 328)  # nothing is there
    page(app, 2, 0)
    app.click(438, 328)
    chapter_list(app, 2)
    app.click(438, 328)
    hint(app, SHELF[0] + PRESS)
    app.click(240, 266)
    hint(app, EMPTY_PROMPT)


TESTS = (
    (walks_shelf_and_list,),
    (walks_examples_and_words,),
    (walks_pages,),
    (walks_last_page,),
    (goes_back_one_step,),
    (finds_its_place_again,),
    (mouse_reads_too,),
)

if __name__ == "__main__":
    run_all(TESTS)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
