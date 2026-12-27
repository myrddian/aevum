/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// How a pane's lists begin to run on the GPU path (draw_gpu.HC): its texture first has everything the
// GUI's copy has. Needing a second texture for that is the exception, and never having room for one does
// not send the lists to the software path, which can take seconds over a large window.

// Gives the pane a fresh texture for GpuStart's copy and retires the old one, released once no list
// or frame reads it (TexturesRelease): the device makes an upload into a texture a frame reads wait
// (ruling R18). False when there is no room for a second one: the pane keeps its texture untouched.
static Bool GpuFresh(class Pane *p)
{
    CoreResource old = p->texture;
    CoreView image = p->image;
    Bool made;

    p->texture = 0;
    p->image = 0;
    if (PaneTexture(p, &made, PICTURE_COPY) == 0) {
        retired[retired_count++] = old;
        return true;
    }
    // A texture made whose view failed goes back at once: nothing has read it.
    if (p->texture && core_release(display, p->texture) == 0) {
        desk_textures--;
    }
    p->texture = old;
    p->image = image;
    return false;
}

// Brings the pane's texture up to the GUI's copy, in which the area owed is newer: in a fresh texture
// or, when VRAM is short, in the pane's own, in whole rows. False when the device refuses that.
static Bool GpuCopy(class Pane *p, I32 *owed)
{
    I32 w = p->surface_w;
    I32 at = owed[1] * w;

    if (GpuFresh(p)) {
        ScreenUpload(p, 0, 0, w, p->surface_h);
        // The copy has no smooth text shades: the texture no longer shows the pool's pairs.
        p->smooth_pairs = 0;
        return true;
    }
    return core_upload(display, p->texture, at, p->surface + at, owed[3] * w, NULL) == 0;
}

// The pane's first list on the GPU. Its texture has the GUI's copy already, unless software lists or
// presents have changed that since the last frame (GpuCopy); the patch still owed is then shown with
// the step. False, with nothing changed, when the copy fails: the caller runs the list in software.
static Bool GpuStart(class Pane *p)
{
    I32 owed[4];

    // Lists still to run may use the texture.
    GpuSettle();
    PixelsUnion(p->patch, p->draw_held, owed);
    if (owed[2] && p->surface && !GpuCopy(p, owed)) {
        return false;
    }
    memcpy(p->draw_held, owed, sizeof(owed));
    memset(p->patch, 0, sizeof(p->patch));
    p->draw_gpu = !failure;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
