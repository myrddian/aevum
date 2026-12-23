/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_ABOUT_H
#define AEVUM_ABOUT_H

/* ABOUT, the desktop's About window. Its parts share this header: about.c the window and its root
 * object, figures.c the figures it shows and where they come from, and heading.c the two classes it
 * draws itself, the large name and the rule between groups. */

#include <stdbool.h>
#include <stdint.h>

#include "kit.h"

#define ABOUT_FIGURES 6
#define ABOUT_TEXT 32 /* a figure's text with its NUL */

/* One reading of every figure, as text. A figure whose source did not answer is the empty string. */
typedef struct {
    char text[ABOUT_FIGURES][ABOUT_TEXT];
} AboutFigures;

/* The label of figure i, in the order the window shows them. */
const char *about_figure_name(int32_t i);
/* The desktop's figures are left out while its queue is full, which wait waits out for a while: the first
 * read decides which rows the window has, and those once a second must not hold up its events. */
void about_figures_read(AboutFigures *out, bool wait);

/* "AboutHeading": KIT_PROP_TEXT, borrowed, in the machine's font at ABOUT_SCALE times its size, in
 * ink. "AboutRule": an etched line across the middle of its area. */
#define ABOUT_SCALE 3
extern const KitClassTable about_heading_class;
extern const KitClassTable about_rule_class;

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
