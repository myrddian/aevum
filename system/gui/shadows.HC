/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Two shades of each session colour. Read DST in the output band so
// the retained composite, console cells and window captures stay clean.
#define SHADOW_REACH 8
#define SHADOW_COLOURS 80

static Bool shadows;
static CoreProgram shade_program, sampler_program[2];
static CoreBinding soft_shadow, deep_shadow, right_shadow, bottom_shadow;
// The remaps of soft_shadow and deep_shadow, and the index a moving shadow shades each entry as.
static U8 shadow_soft[256], shadow_deep[256], shadow_source[256];

// Both dimensions are snapped to multiples of eight. Bit 2 of the
// coordinate across the strip selects the outer four pixels. Subtract
// 80 for that lighter shade. Leave the leading corner unshaded. The
// shade is of R5, the source remap of the pixel: a smooth text pool entry
// becomes its pair's paper or ink, every other index itself.
static I32 ShadowSampler(CoreBinding *binding, Bool right)
{
    U32 code[30] = {
        0x10000000u, 0x4a880000u, // TEX R0 | REMAP R5,R0,T0
        0, 0x38580010u,           // CMPLT R5,16
        0, 0x04d80010u,           // ADD R1,R5,16
        0, 0x30950000u,           // SEL R1,R1,R5
        0, 0x55000000u,           // LDX R2
        0, 0x59800000u,           // LDY R3
        0, 0x2a230000u,           // MIN R4,R2,R3
        0, 0x0d280004u,           // AND R2,R2,4
        0, 0x25280014u,           // MUL16 R2,R2,20
        0, 0x049800a0u,           // ADD R1,R1,160
        0, 0x08920000u,           // SUB R1,R1,R2
        0, 0x3c480004u,           // CMPGE R4,4
        0, 0x30100000u,           // SEL R0,R1,R0
        0, 0x3c080000u,           // CMPGE R0,0
        0, 0x5c000000u            // OUT R0
    };
    if (!right) {
        code[15] = 0x0d380004u;   // AND R2,R3,4
    }
    I32 status;
    if ((!sampler_program[right] &&
         (status = core_program(display, CORE_PP_V1, code, 15, &sampler_program[right]))) ||
        (status = core_bind(display, sampler_program[right], binding)) ||
        (status = core_bind_remap(display, *binding, 0, shadow_source))) {
        return status;
    }
    return core_bind_surface(display, *binding, 0, done_source);
}

static I32 ShadowOpen()
{
    if (!shadows) {
        return 0;
    }
    // DST R0 | REMAP R0,R0,T0 then OUT R0. Overlaps take the darker
    // shade only once, independent of the order of the visible strips.
    U32 code[4] = {0x40000000u, 0x48080000u, 0, 0x5c000000u};
    U8 *soft = shadow_soft;
    U8 *deep = shadow_deep;
    for (I32 i = 0; i < 256; i++) {
        soft[i] = i;
        deep[i] = i;
        shadow_source[i] = i;
    }
    for (I32 i = 0; i < SHADOW_COLOURS; i++) {
        I32 source = i < 16 ? i : i + 16;
        soft[source] = 96 + i;
        deep[source] = 176 + i;
        deep[96 + i] = 176 + i;
    }
    SmoothShadowMap(soft, deep, shadow_source);
    I32 status;
    if ((!shade_program && (status = core_program(display, CORE_PP_V1, code, 2, &shade_program))) ||
        (status = core_bind(display, shade_program, &soft_shadow)) ||
        (status = core_bind(display, shade_program, &deep_shadow)) ||
        (status = core_bind_remap(display, soft_shadow, 0, soft))) {
        return status;
    }
    if ((status = core_bind_remap(display, deep_shadow, 0, deep)) ||
        (status = ShadowSampler(&right_shadow, true))) {
        return status;
    }
    return ShadowSampler(&bottom_shadow, false);
}

// Blend toward midnight blue with integer arithmetic. Preserve the
// underlying sunset bands, icon detail and the text in lower windows.
static U32 ShadowTint(U32 rgb, U32 keep)
{
    U32 rb = ((rgb & 0xff00ff) * keep + 0x060015 * (8 - keep)) >> 3;
    U32 g = ((rgb & 0xff00) * keep + 0x0700 * (8 - keep)) >> 3;
    return (rb & 0xff00ff) | (g & 0xff00);
}

static U0 ShadowPalette(class Theme *t)
{
    if (!shadows) {
        return;
    }
    U32 colours[2 * SHADOW_COLOURS];
    for (I32 i = 0; i < SHADOW_COLOURS; i++) {
        U32 rgb = i < 16 ? t->palette[i] : (i < 48 ? sky_colours[i - 16] : art_colours[i - 48]);
        colours[i] = ShadowTint(rgb, 6);
        colours[SHADOW_COLOURS + i] = ShadowTint(rgb, 4);
    }
    ScreenColours(96, colours, 2 * SHADOW_COLOURS);
}

// After the smooth text pool changes hands: its entries' tints (smooth_text.HC), bound again.
static U0 ShadowPool()
{
    if (!shadows || !soft_shadow) {
        return;
    }
    SmoothShadowMap(shadow_soft, shadow_deep, shadow_source);
    if (!failure) {
        failure = core_bind_remap(display, soft_shadow, 0, shadow_soft);
    }
    if (!failure) {
        failure = core_bind_remap(display, deep_shadow, 0, shadow_deep);
    }
    if (!failure) {
        failure = core_bind_remap(display, right_shadow, 0, shadow_source);
    }
    if (!failure) {
        failure = core_bind_remap(display, bottom_shadow, 0, shadow_source);
    }
}

static CoreRect ShadowBounds(CoreRect r)
{
    if (!shadows) {
        return r;
    }
    r.w = DeskClamp(r.w + SHADOW_REACH, 0, GUI_WIDTH - r.x);
    r.h = DeskClamp(r.h + SHADOW_REACH, 0, DESK_BOTTOM - r.y);
    return r;
}

// Whether area reaches the shadow that rect casts.
static Bool ShadowReach(CoreRect r, CoreRect area)
{
    I32 x = r.x + r.w;
    I32 y = r.y + r.h;
    return area.x < x + SHADOW_REACH && area.y < y + SHADOW_REACH && area.x + area.w > r.x &&
           area.y + area.h > r.y && (area.x + area.w > x || area.y + area.h > y);
}

static Bool ShadowNear(class Pane *p, CoreRect area)
{
    return !p->hidden && ShadowReach(Bounds(p), area);
}

// The card above every window: the open menu's or the Run box's, which are never open together.
static Bool TopCard(CoreRect *r)
{
    return MenuDropRect(r) || RunCard(r);
}

static Bool ShadowTouches(CoreRect rect)
{
    CoreRect card;
    if (shadows && ON_DESK(&gui) && TopCard(&card) && ShadowReach(card, rect)) {
        return true;
    }
    if (shadows && ON_DESK(&gui)) {
        for (I32 z = 0; z < stack_size; z++) {
            if (ShadowNear(&gui.panes[stack_order[z]], rect)) {
                return true;
            }
        }
    }
    return false;
}

// Clip a strip to the destination and subtract opaque windows above
// its caster. The inspector card, an open menu and the Run box are always above the window stack.
static I32 ShadowStrip(CoreRect area, CoreRect r, I32 z, CoreBinding shade)
{
    CoreRect clip;
    if (!Intersect(area, r, &clip)) {
        return 0;
    }
    CoreRect card;
    Bool menu = TopCard(&card);
    while (z < stack_size || (z == stack_size && (captured || inspected >= 0 || menu))) {
        CoreRect mask = {INSPECT_X * 8, INSPECT_Y * 16, INSPECT_W * 8, (INSPECT_ACTIONS + 1) * 16};
        if (z < stack_size) {
            class Pane *p = &gui.panes[stack_order[z]];
            if (p->hidden) {
                z++;
                continue;
            }
            mask = Bounds(p);
        } else if (captured) {
            mask = target;
        } else if (inspected < 0) {
            mask = card;
        }
        z++;
        CoreRect hit;
        if (Intersect(clip, mask, &hit)) {
            CoreRect rest[4];
            I32 n = Outside(clip, hit, rest);
            for (I32 i = 0; i < n; i++) {
                I32 status = ShadowStrip(area, rest[i], z, shade);
                if (status) {
                    return status;
                }
            }
            return 0;
        }
    }
    clip.x -= area.x;
    clip.y -= area.y;
    return core_draw(&draft, shade, clip);
}

static I32 ShadowEdge(CoreRect area, CoreRect r, I32 z, I32 depth, CoreBinding shade)
{
    // Match the moving samplers at the two leading corners and the
    // junction, where the horizontal strip takes the entire last eight pixels.
    CoreRect right = {r.x + r.w, r.y + 4, depth, r.h - 4};
    CoreRect bottom = {r.x + 4, r.y + r.h, r.w + 4, depth};
    I32 status = ShadowStrip(area, right, z, shade);
    return status ? status : ShadowStrip(area, bottom, z, shade);
}

static I32 WindowShadow(CoreRect area, CoreRect r, I32 z)
{
    I32 status = ShadowEdge(area, r, z, SHADOW_REACH, soft_shadow);
    return status ? status : ShadowEdge(area, r, z, 4, deep_shadow);
}

// The snapshot fills the client rectangle only. Fetch the two narrow
// margins from the current desktop before casting its moving shadow.
static I32 MovingShadow(CoreRect area)
{
    CoreRect right = {target.w, 0, area.w - target.w, target.h};
    CoreRect bottom = {0, target.h, area.w, area.h - target.h};
    U32 offset = area.x | (area.y << 16);
    I32 status = 0;
    if (right.w && !(status = core_bind_uniform(display, right_shadow, 16, offset))) {
        status = core_draw(&draft, right_shadow, right);
    }
    if (!status && bottom.h && !(status = core_bind_uniform(display, bottom_shadow, 16, offset))) {
        status = core_draw(&draft, bottom_shadow, bottom);
    }
    return status;
}

static I32 OutputShadows(CoreRect area, Bool moving)
{
    if (!shadows || !ON_DESK(&gui) || area.y >= DESK_BOTTOM) {
        return 0;
    }
    if (moving) {
        I32 status = MovingShadow(area);
        if (status || stack_size == 1) {
            return status;
        }
    }
    area.h = DeskClamp(area.h, 0, DESK_BOTTOM - area.y);
    for (I32 z = 0; z < stack_size; z++) {
        class Pane *p = &gui.panes[stack_order[z]];
        if (ShadowNear(p, area)) {
            I32 status = WindowShadow(area, Bounds(p), z + 1);
            if (status) {
                return status;
            }
        }
    }
    // The open menu's or the Run box's card is above every window, so nothing masks its shadow.
    CoreRect card;
    if (TopCard(&card) && ShadowReach(card, area)) {
        return WindowShadow(area, card, stack_size + 1);
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
