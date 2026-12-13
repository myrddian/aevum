# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Drive the live desktop through the native guest Listener and actual mouse events."""

from objects import boot, Desktop, IMAGE


def run(machine):
    d = Desktop(machine)
    d.click(60, 468)
    for _ in range(3):
        machine.step(50_000_000)

    def evaluate(form, expected):
        d.send(text=form + "\n", clocks=45_000_000)
        assert d.lines(5)[-2:] == [expected, "LISP>"], (form, d.lines(5))

    def editor():
        machine.step(50_000_000)
        d.expect(12, "PIXEL   SPRITE STUDIO")
        # Blue eye at column 5, row 8 of the supplied 16 by 16 Hero.
        rgb = machine.tool("frame_read", x=468, y=384, w=1, h=1)["rows"]
        assert rgb == ["29adff"], (rgb, d.lines(5))
        d.click(844, 200)

    evaluate('(desktop-find "missing")', "NIL")
    evaluate('(desktop-id (desktop-add-sprite "hero" "/DEMO/HERO.PX"))', '"hero"')
    evaluate('(defparameter *sprite* (desktop-find "HERO"))', "*SPRITE*")
    evaluate('(sprite-p *sprite*)', "T")
    evaluate('(desktop-target *sprite*)', '"/DEMO/HERO.PX"')
    evaluate('(desktop-inspect *sprite*)', "T")
    d.expect(17, "sprite")
    d.expect(24, "/DEMO/HERO.PX")
    d.dismiss()
    evaluate('(desktop-invoke *sprite* :edit)', "T")
    editor()
    d.send(0x01010043, text="desktop mkdir Games\n")
    evaluate('(desktop-id (desktop-make-shadow *sprite* "Games"))', '"LINK1"')
    d.expect(1, "[Up] GAMES")
    evaluate('(desktop-id (desktop-resolve (desktop-find "LINK1")))', '"hero"')

    # The shadow must dispatch the target's method, even for an interactive
    # click while the user is halfway through another expression.
    evaluate('(defmethod desktop-open ((obj sprite)) (desktop-name obj))', "DESKTOP-OPEN")
    evaluate('(desktop-invoke (desktop-find "LINK1") :open)', '"hero"')
    d.send(text="(+ 40 ")
    d.click(60, 68)
    assert d.lines(5)[-1].endswith("(+ 40"), d.lines(5)
    d.send(text="2)\n", clocks=45_000_000)
    assert d.lines(5)[-4:] == ["42", "LISP> [desktop open]", '"hero"', "LISP>"], d.lines(5)

    evaluate('(defmethod desktop-open ((obj sprite)) (pixel-edit obj))', "DESKTOP-OPEN")
    d.click(60, 68)
    editor()
    assert d.lines(5)[-3:] == ["LISP> [desktop open]", "T", "LISP>"], d.lines(5)

    # Repeated calls exceed the number of shared handles in the kernel.
    d.send(text='(dotimes (i 35) (desktop-find "hero"))\n')
    for _ in range(4):
        machine.step(50_000_000)
    assert d.lines(5)[-2:] == ["NIL", "LISP>"], d.lines(5)
    evaluate('(defmethod desktop-open ((obj sprite)) 99)', "DESKTOP-OPEN")
    d.send(text=":quit\n")
    machine.step(40_000_000)
    d.click(60, 68)
    editor()


with boot(IMAGE, "--disk-volatile") as guest:
    run(guest)
print("Desktop Lisp: live methods, shadows, inspection, editor, queue and cleanup passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
