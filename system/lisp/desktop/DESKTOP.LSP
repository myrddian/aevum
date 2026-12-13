; Copyright (c) 2026 Enzo Reyes.
; Licensed under the GNU General Public License, version 3 or any later version.
; Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
; See LICENSE for the terms governing use, modification, and redistribution.

; Keep a value snapshot in this world. Actions resolve its ID with the GUI.
(defstruct sprite info)
(defstruct document info)
(defstruct folder info)
(defstruct program info)
(defstruct console info)
(defstruct listener info)
(defstruct shadow info)

(defun %desktop-value (info)
  (let ((kind (nth 1 info)))
    (cond ((null info) nil)
          ((equal kind "sprite") (make-sprite :info info))
          ((equal kind "document") (make-document :info info))
          ((equal kind "folder") (make-folder :info info))
          ((equal kind "program") (make-program :info info))
          ((equal kind "console") (make-console :info info))
          ((equal kind "listener") (make-listener :info info))
          ((equal kind "shadow") (make-shadow :info info)))))

(defun desktop-info (obj)
  (cond ((sprite-p obj) (sprite-info obj))
        ((document-p obj) (document-info obj))
        ((folder-p obj) (folder-info obj))
        ((program-p obj) (program-info obj))
        ((console-p obj) (console-info obj))
        ((listener-p obj) (listener-info obj))
        ((shadow-p obj) (shadow-info obj))
        ((consp obj) obj)))

(defun desktop-id (obj) (car (desktop-info obj)))
(defun desktop-class (obj) (nth 1 (desktop-info obj)))
(defun desktop-path (obj) (nth 2 (desktop-info obj)))
(defun desktop-target (obj) (nth 3 (desktop-info obj)))
(defun desktop-name (obj) (nth 4 (desktop-info obj)))
(defun desktop-find (id) (%desktop-value (%desktop 'find id)))
(defun desktop-add-sprite (id path) (%desktop-value (%desktop 'add-sprite id path)))
(defun desktop-inspect (obj) (%desktop 'inspect (desktop-id obj)) t)
(defun desktop-default-open (obj) (%desktop 'open (desktop-id obj)) t)
(defun desktop-edit (obj) (%desktop 'edit (desktop-id obj)) t)
(defun pixel-edit (obj) (when (sprite-p obj) (desktop-edit obj)))

(defun desktop-make-shadow (obj folder)
  (%desktop-value (%desktop 'shadow (desktop-id obj) folder)))

(defmethod desktop-open (obj) (desktop-default-open obj))

(defun desktop-resolve (obj)
  (let ((current (desktop-find (desktop-id obj))))
    (if (shadow-p current)
        (desktop-find (nth 5 (desktop-info current)))
        current)))

(defun desktop-invoke (obj verb)
  (case verb
    (:open (let ((target (desktop-resolve obj))) (when target (desktop-open target))))
    (:inspect (desktop-inspect obj))
    (:edit (desktop-edit obj))
    (otherwise nil)))

(defun %desktop-dispatch ()
  (let ((obj (%desktop-value (%desktop 'event))))
    (when obj (desktop-open obj))))

; SPDX-FileCopyrightText: 2026 Enzo Reyes
; SPDX-License-Identifier: GPL-3.0-or-later
