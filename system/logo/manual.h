/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_MANUAL_H
#define LOGO_MANUAL_H

/* The manual's text. A line starting "= " opens a chapter, a line holding only "-" starts a new
 * page, and lines starting with four spaces are the page's example. Chapters and pages count from
 * zero. The host tests compile this, so no guest headers. */
#include <stdbool.h>

#define MANUAL_ROWS 16
#define MANUAL_COLUMNS 56
#define MANUAL_TEXT (MANUAL_ROWS * (MANUAL_COLUMNS + 1) + 1) /* room for any page's text */

int manual_chapters(const char *text);
int manual_pages(const char *text);
int manual_chapter_page(const char *text, int chapter); /* its first page, or -1 */
void manual_title(const char *text, int chapter, char *title, int size);
/* Split a page into its text and its example, which is empty when it has none. Together they have
 * at most MANUAL_ROWS lines of MANUAL_COLUMNS. False when there is no such page, or when some of it
 * did not fit. Then what fits of the text is there, and no example. */
bool manual_page(const char *text, int page, char *body, int size, char *example, int room);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
