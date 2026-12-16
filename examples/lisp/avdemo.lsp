; Copyright (c) 2026 Enzo Reyes.
; Licensed under the GNU General Public License, version 3 or any later version.
; Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
; See LICENSE for the terms governing use, modification, and redistribution.

; Graphics and sound each belong to one logical process in this Lisp world.
(setq *av-stop* nil)
(setq *av-drawing* nil)
(setq *av-playing* nil)

; End the worker loops through their surrounding condition handlers.
(defun av-stopped ()
  (error (make-condition 'control-error :report "Demo stopped")))

(defun av-drawing ()
  (device-call :gfx-open 2 1)
  (device-call :gfx-palette-set 20 1583590)
  (device-call :gfx-palette-set 21 15762773)
  (handler-case
      ; Replay the same 32 positions 125 times, checking stop on every frame.
      (dotimes (pass 125)
        (dotimes (i 32)
          (when *av-stop* (av-stopped))
          (device-call :gfx-fill 24 176 176 64 20)
          (device-call :gfx-fill
                       (aref #(32 36 40 44 48 52 56 60 64 68 72 76 80 84 88 92
                               96 100 104 108 112 116 120 124 128 132 136 140 144 148 152 156) i)
                       192 32 32 21)
          (device-call :gfx-present)))
    (control-error () nil))
  (device-call :gfx-close)
  :graphics-closed)

(defun av-sound ()
  (device-call :snd-init)
  (device-call :snd-master 160 160)
  (device-call :snd-mod-load "/MUSIC/TEST.MOD")
  (let ((pcm (make-byte-vector 8))
        (sample (device-call :snd-sample-begin 8 1)))
    (dotimes (i 4)
      (%byte-set pcm i 112)
      (%byte-set pcm (+ i 4) 144))
    (device-call :snd-sample-write sample 0 (vector pcm 0 8))
    (device-call :snd-sample-commit sample)
    (device-call :snd-mod-play)
    (let ((effect (device-call :snd-effect-sample
                               (vector sample 0 8 0 8 65536 90 240 0) 1 0)))
      (handler-case
          (dotimes (i 8000)
            (when *av-stop* (av-stopped))
            (device-call :snd-update)
            (unless (device-call :snd-await)
              (%sleep 10)))
        (control-error () nil))
      (device-call :snd-effect-cancel effect)))
  (device-call :snd-shutdown)
  :sound-closed)

(defun av-start ()
  (setq *av-stop* nil)
  (setq *av-drawing* (%spawn #'av-drawing))
  (setq *av-playing* (%spawn #'av-sound))
  (list *av-drawing* *av-playing*))

(defun av-stop ()
  (setq *av-stop* t)
  (let ((result (list (%join *av-drawing*) (%join *av-playing*))))
    (setq *av-drawing* nil)
    (setq *av-playing* nil)
    result))

; SPDX-FileCopyrightText: 2026 Enzo Reyes
; SPDX-License-Identifier: GPL-3.0-or-later
