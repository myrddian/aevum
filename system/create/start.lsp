;; Copyright (c) 2026 Enzo Reyes.
;; GNU GPL version 3 or later. No warranty.
;; See LICENSE for the terms.

;; Gem Run. Collect every pink gem.
;; Try changing the start or the wall rule.
(defparameter *x* 1)
(defparameter *y* 1)

(defun move (x y)
  (let ((cell (tile x y)))
    (unless (or (= cell 1) (= cell 3))
      (setq *x* x)
      (setq *y* y))))

(defun update ()
  (when (tap :left)  (move (- *x* 1) *y*))
  (when (tap :right) (move (+ *x* 1) *y*))
  (when (tap :up)    (move *x* (- *y* 1)))
  (when (tap :down)  (move *x* (+ *y* 1)))
  (when (= (tile *x* *y*) 2)
    (put *x* *y* 0)
    (tone (+ 72 (mod (count 2) 8))))
  (spr 0 0 (* *x* 8) (* *y* 8) -1)
  (when (= (count 2) 0)
    (banner "ALL GEMS FOUND!   Q TO EXIT")))

;; SPDX-FileCopyrightText: 2026 Enzo Reyes
;; SPDX-License-Identifier: GPL-3.0-or-later
