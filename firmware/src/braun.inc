/* Disco Desk interface, "Braun": a calm instrument after Rams and Lubs. Convex keys lit from above,
   small lamps, lowercase grey labels, numbered scales. Apart from the apps' own icons on the keys, colour
   only marks function: signal orange for what waits and for errors, a green lamp for running or ok, a
   yellow second hand. Day and night
   palettes. Included by visual.inc; shares its state, touch ids and text helpers. */

typedef struct {
    unsigned bg, key, hi, lo, ink, grey, rule, sh, sig, sig_ink, gr, off, yel, face, press;
    int sh_a, sh2_a; /* shadow strengths out of 256: the contact shadow and the soft one */
} BPal;
/* mirrored from the mockup's .day and .night custom properties */
static const BPal b_pals[2] = {
    {0xE8E4DAu, 0xF4F1E9u, 0xFFFFFFu, 0xE4DFD3u, 0x22201Cu, 0x8A857Bu, 0xCFC9BCu, 0x46371Eu, 0xE0561Cu, 0xFFFFFFu,
     0x5A8F3Cu, 0xCBC5B8u, 0xEDB222u, 0xF4F1E9u, 0xDDD8CCu, 56, 20},
    {0x151412u, 0x25231Fu, 0x34312Cu, 0x1D1B18u, 0xECE6D8u, 0x8D877Bu, 0x2E2B27u, 0x000000u, 0xE8692Cu, 0x1A120Cu,
     0x7FB35Au, 0x3A3631u, 0xE9B53Au, 0x1E1C19u, 0x302D28u, 141, 77},
};
static const BPal *bp = &b_pals[0];
static const char *b_length_names[4] = {"kurz", "sprint", "tief", "flow"};

/* geometry on the mockup's 8 px grid */
#define B_X0 12
#define B_TW 224
#define B_TH 104
#define B_GAP 8
#define B_TY0 32
#define B_R 12
#define B_TITLE 16
#define B_ICON_IN 10 /* app icon inset from a key's top right corner */
#define B_DOTS_Y 260
#define B_PILL_Y 220
#define B_PILL_H 40
#define B_SCALE_Y 146
#define B_BREAK_Y 120
#define B_DIAL_CX 240
#define B_DIAL_CY 126
#define B_DIAL_R 112

/* The minute shown in D.clock began at this tick; the host only sends HH:MM, so seconds are counted
   from the moment the minute last changed. main.c sets it when a new minute arrives. */
static uint32_t b_minute_at;

/* ---- cached layer: everything static on a page, rebuilt when its key changes ---- */
#ifndef UI_LAYER
static uint32_t ui_layer_mem[W * H];
#define UI_LAYER ui_layer_mem
#endif
static int b_layer_key = -1;
static void b_layer(int key, void (*build)(void)) {
    if (key != b_layer_key) {
        uint32_t *keep = surface;
        surface = UI_LAYER;
        build();
        surface = keep;
        b_layer_key = key;
    }
    memcpy(surface, UI_LAYER, sizeof(uint32_t) * W * H);
}

/* ---- text by baseline ---------------------------------------------------- */
static int b_asc(int size) { return (size * 78 + 50) / 100; } /* matches tools/make_font.py */
static void b_text(int x, int base, const char *s, int size, unsigned c) { txt(x, base - b_asc(size), s, size, c); }
static int b_text_r(int right, int base, const char *s, int size, unsigned c) {
    int w = tw(s, size);
    b_text(right - w, base, s, size, c);
    return w;
}
static void b_text_c(int cx, int base, const char *s, int size, unsigned c) {
    b_text(cx - tw(s, size) / 2, base, s, size, c);
}
static void b_fit(int x, int base, const char *s, int size, unsigned c, int width) {
    if (width > 8)
        fit(x, base - b_asc(size), s, size, c, width);
}
static void b_dur(char *out, int n, int seconds) {
    int m = seconds / 60;
    if (m >= 60)
        snprintf(out, (size_t)n, "%d h %02d", m / 60, m % 60);
    else
        snprintf(out, (size_t)n, "%d min", m);
}

/* ---- shapes -------------------------------------------------------------- */
static int b_clamp16(int v) { return v < 0 ? 0 : v > 16 ? 16 : v; }
/* Share of a Gaussian-blurred edge at t (1/16 sigma) outside it, 0..256: 0.5 * erfc(t / sqrt 2). */
static int b_phi(int t16) {
    static const unsigned char lut[13] = {128, 103, 79, 58, 41, 27, 17, 10, 6, 3, 2, 1, 0};
    int neg = t16 < 0;
    if (neg)
        t16 = -t16;
    int i = t16 >> 2, v = i >= 12 ? 0 : lut[i] + (lut[i + 1] - lut[i]) * (t16 & 3) / 4;
    return neg ? 256 - v : v;
}
/* Signed distance in 1/16 px from a point (1/16 px) to a rounded rectangle; negative inside. */
static int b_sdf(int px, int py, int x, int y, int w, int h, int r) {
    int qx = abs(px - (x * 16 + w * 8)) - (w * 8 - r * 16), qy = abs(py - (y * 16 + h * 8)) - (h * 8 - r * 16);
    int ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
    int out = ox && oy ? ui_isqrt((unsigned)(ox * ox + oy * oy)) : ox + oy;
    return out + (in < 0 ? in : 0) - r * 16;
}
/* box-shadow: the rectangle moved down by dy16 and blurred with sigma16; skips what the key covers. */
static void b_shadow(int x, int y, int w, int h, int r, int dy16, int sigma16, int a) {
    int ext = (sigma16 * 3 + dy16 + 15) / 16 + 1, inv = 4096 / sigma16;
    for (int j = y - ext; j < y + h + ext; j++) {
        if (j < 0 || j >= H)
            continue;
        int inner = j >= y + 2 && j < y + h - 2;
        for (int i = x - ext; i < x + w + ext; i++) {
            if (i < 0 || i >= W)
                continue;
            if (inner && i == x + r) {
                i = x + w - r - 1;
                continue;
            }
            int d = b_sdf(i * 16 + 8, j * 16 + 8 - dy16, x, y, w, h, r);
            int al = b_phi(d * inv >> 8) * a >> 8;
            if (al > 0)
                blend(i, j, bp->sh, (unsigned)al);
        }
    }
}
static void b_shadows(int x, int y, int w, int h, int r, int dy, int blur) {
    b_shadow(x, y, w, h, r, 16, 8, bp->sh_a);
    b_shadow(x, y, w, h, r, dy * 16, blur * 8, bp->sh2_a);
}
/* One row of a rounded rectangle with anti-aliased corners. */
static void b_row(int x, int y, int w, int h, int r, int j, unsigned c) {
    if (j >= r && j < h - r) {
        box(x, y + j, w, 1, c);
        return;
    }
    for (int i = 0; i <= r; i++) {
        int cv = ui_cover(i, j, w, h, r);
        if (cv == 16) {
            box(x + i, y + j, w - 2 * i, 1, c);
            break;
        }
        if (cv) {
            blend(x + i, y + j, c, (unsigned)cv * 16);
            blend(x + w - 1 - i, y + j, c, (unsigned)cv * 16);
        }
    }
}
/* Convex key face: light from above, a flat middle, a darker lower edge (stops in permille). */
static unsigned b_grad(int j, int h, int top, int flat_from, int flat_to) {
    int t = j * 1000 / (h > 1 ? h - 1 : 1);
    if (t < flat_from)
        return mix(bp->hi, bp->key, (unsigned)((t - top) * 256 / (flat_from - top)));
    if (t < flat_to)
        return bp->key;
    return mix(bp->key, bp->lo, (unsigned)((t - flat_to) * 256 / (1000 - flat_to)));
}
static void b_key(int x, int y, int w, int h, int r) {
    for (int j = 0; j < h; j++)
        b_row(x, y, w, h, r, j, b_grad(j, h, -400, 300, 700));
}
static void b_pill(int x, int y, int w, int h) {
    for (int j = 0; j < h; j++)
        b_row(x, y, w, h, h / 2, j, b_grad(j, h, -400, 400, 400));
}
/* Pressed: flat and sunk, with an inner shadow from the top edge (inset 0 2px 4px). */
static void b_pressed(int x, int y, int w, int h, int r) {
    for (int j = 0; j < h; j++)
        b_row(x, y, w, h, r, j, bp->press);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            if (j > 9 && j < h - 4 && i == 9) {
                i = w - 10;
                continue;
            }
            int cv = ui_cover(i, j, w, h, r);
            if (!cv)
                continue;
            int s = b_sdf(i * 16 + 8, j * 16 + 8, 0, 2, w, h, r);
            int a = (256 - b_phi(s * 8)) * bp->sh_a >> 8; /* sigma 2 px */
            if (a > 0)
                blend(x + i, y + j, bp->sh, (unsigned)(a * cv >> 4));
        }
}
/* An empty slot: a hairline in the ground, no key. */
static void b_slot(int x, int y, int w, int h, int r) {
    rounded(x, y, w, h, r, bp->rule);
    rounded(x + 1, y + 1, w - 2, h - 2, r - 1, bp->bg);
}
/* Anti-aliased disc, centre and radius in 1/16 px. */
static void b_disc(int cx, int cy, int r, unsigned c, int a) {
    int x0 = (cx - r) / 16 - 1, x1 = (cx + r) / 16 + 1, y0 = (cy - r) / 16 - 1, y1 = (cy + r) / 16 + 1;
    int in2 = (r - 8) * (r - 8);
    for (int j = y0; j <= y1; j++)
        for (int i = x0; i <= x1; i++) {
            int dx = i * 16 + 8 - cx, dy = j * 16 + 8 - cy, d2 = dx * dx + dy * dy;
            int cov = d2 <= in2 ? 16 : b_clamp16(r - ui_isqrt((unsigned)d2) + 8);
            if (cov)
                blend(i, j, c, (unsigned)(cov * a >> 4));
        }
}
/* A lamp: 8 px, ringed in the key's low tone, shaded inside along the bottom. Centre on a pixel corner. */
/* A state dot on an icon's corner, centre in 1/16 px: 4.5 px of colour in a 2 px ring of the key's surface. */
static void b_badge(int cx16, int cy16, unsigned ring, unsigned c) {
    for (int j = (cy16 >> 4) - 8; j <= (cy16 >> 4) + 8; j++)
        for (int i = (cx16 >> 4) - 8; i <= (cx16 >> 4) + 8; i++) {
            int dx = i * 16 + 8 - cx16, dy = j * 16 + 8 - cy16;
            int d = ui_isqrt((unsigned)(dx * dx + dy * dy));
            int r = b_clamp16(104 - d + 8), k = b_clamp16(72 - d + 8);
            if (r)
                blend(i, j, ring, (unsigned)r * 16);
            if (k)
                blend(i, j, c, (unsigned)k * 16);
        }
}
static void b_lamp(int cx, int cy, unsigned c) {
    for (int j = cy - 6; j < cy + 6; j++)
        for (int i = cx - 6; i < cx + 6; i++) {
            int dx = i * 16 + 8 - cx * 16, dy = j * 16 + 8 - cy * 16;
            int d = ui_isqrt((unsigned)(dx * dx + dy * dy));
            int ring = b_clamp16(88 - d + 8), core = b_clamp16(64 - d + 8);
            if (ring)
                blend(i, j, bp->lo, (unsigned)ring * 16);
            if (core) {
                blend(i, j, c, (unsigned)core * 16);
                int ds = ui_isqrt((unsigned)(dx * dx + (dy + 16) * (dy + 16)));
                int sh = ds - 64 + 16;
                sh = sh < 0 ? 0 : sh > 32 ? 32 : sh;
                if (sh)
                    blend(i, j, 0, (unsigned)(sh * 77 / 32 * core >> 4));
            }
        }
}
/* Vertical bar centred on x16 (1/16 px), w16 wide, anti-aliased across. */
static void b_vbar(int x16, int y, int h, int w16, unsigned c) {
    int l = x16 - w16 / 2, r = l + w16;
    for (int px = l >> 4; px <= (r - 1) >> 4; px++) {
        int a0 = px * 16 > l ? px * 16 : l, a1 = px * 16 + 16 < r ? px * 16 + 16 : r;
        if (a1 <= a0)
            continue;
        unsigned al = (unsigned)(a1 - a0) * 16;
        for (int j = 0; j < h; j++)
            blend(px, y + j, c, al >= 256 ? 255 : al);
    }
}
/* A straight bar with butt ends from A to B (1/16 px), w16 wide. */
static void b_bar(int ax, int ay, int bx, int by, int w16, unsigned c) {
    int dx = bx - ax, dy = by - ay, L = ui_isqrt((unsigned)(dx * dx + dy * dy));
    if (!L)
        return;
    int pad = w16 / 2 + 16;
    int x0 = ((ax < bx ? ax : bx) - pad) >> 4, x1 = ((ax > bx ? ax : bx) + pad) >> 4;
    int y0 = ((ay < by ? ay : by) - pad) >> 4, y1 = ((ay > by ? ay : by) + pad) >> 4;
    for (int j = y0; j <= y1; j++)
        for (int i = x0; i <= x1; i++) {
            int px = i * 16 + 8 - ax, py = j * 16 + 8 - ay;
            int along = (px * dx + py * dy) / L, across = abs(px * dy - py * dx) / L;
            int ca = b_clamp16(w16 / 2 - across + 8);
            if (!ca)
                continue;
            int c1 = b_clamp16(along + 8), c2 = b_clamp16(L - along + 8);
            int cov = ca * (c1 < c2 ? c1 : c2);
            if (cov)
                blend(i, j, c, (unsigned)(cov >= 256 ? 255 : cov));
        }
}
/* sin and cos of a in 1/4096 turns, times 255, interpolated between the table steps. */
static int b_sin(int a) {
    int p = a & 4095, i = p >> 4, s0 = sin8((unsigned)i), s1 = sin8((unsigned)i + 1);
    return s0 + (s1 - s0) * (p & 15) / 16;
}
static int b_cos(int a) { return b_sin(a + 1024); }

/* Round key: a radial light from 50 % / 30 %, as in the mockup. sig: the signal orange key. */
static void b_round_shadow(int cx, int cy, int r) {
    for (int k = 0; k < 2; k++) {
        int dy16 = k ? 80 : 16, sig = k ? 96 : 8, a = k ? bp->sh2_a : bp->sh_a, inv = 4096 / sig;
        int ext = (sig * 3 + dy16) / 16 + 2;
        for (int j = cy - r - ext; j <= cy + r + ext; j++)
            for (int i = cx - r - ext; i <= cx + r + ext; i++) {
                int dx = i * 16 + 8 - cx * 16, dyb = j * 16 + 8 - cy * 16;
                if (dx * dx + dyb * dyb < (r * 16 - 24) * (r * 16 - 24))
                    continue; /* under the key */
                int dys = dyb - dy16, d = ui_isqrt((unsigned)(dx * dx + dys * dys)) - r * 16;
                int al = b_phi(d * inv >> 8) * a >> 8;
                if (al > 0)
                    blend(i, j, bp->sh, (unsigned)al);
            }
    }
}
static void b_round(int cx, int cy, int r, int sig, int down) {
    unsigned c0 = sig ? 0xF2884Fu : bp->hi, c1 = sig ? bp->sig : bp->key, c2 = sig ? 0xC24A16u : bp->lo;
    int mid = sig ? 600 : 550, hy = cy * 16 - r * 16 * 2 / 5, R = r * 16 * 172 / 100;
    for (int j = cy - r - 1; j <= cy + r; j++)
        for (int i = cx - r - 1; i <= cx + r; i++) {
            int dx = i * 16 + 8 - cx * 16, dy = j * 16 + 8 - cy * 16, d2 = dx * dx + dy * dy;
            int cov = d2 <= (r * 16 - 8) * (r * 16 - 8) ? 16 : b_clamp16(r * 16 - ui_isqrt((unsigned)d2) + 8);
            if (!cov)
                continue;
            unsigned c;
            if (down && !sig) {
                c = bp->press;
                int s = ui_isqrt((unsigned)(dx * dx + (dy - 32) * (dy - 32))) - r * 16;
                c = mix(c, bp->sh, (unsigned)((256 - b_phi(s * 8)) * bp->sh_a >> 8));
            } else {
                int dh = ui_isqrt((unsigned)(dx * dx + (j * 16 + 8 - hy) * (j * 16 + 8 - hy)));
                int t = dh * 1000 / R;
                c = t < mid ? mix(c0, c1, (unsigned)(t * 256 / mid))
                            : mix(c1, c2, (unsigned)((t > 1000 ? 1000 : t) - mid) * 256 / (unsigned)(1000 - mid));
                if (down)
                    c = mix(c, 0, 40);
            }
            blend(i, j, c, (unsigned)cov * 16);
        }
}

/* ---- chrome -------------------------------------------------------------- */
static void b_dots(int active) {
    int x = W / 2 - (PAGE_COUNT * 14 - 4) / 2;
    for (int i = 0; i < PAGE_COUNT; i++, x += 14)
        box(x, B_DOTS_Y, 10, 2, i == active ? bp->ink : bp->off);
}
/* The top line: lamp and words on the left; on the right a grey label and grey numerals (the clock
   unless num says otherwise). A toast or offline takes the left side. */
static void b_top(const char *left, int lamp, unsigned lamp_col, const char *label, const char *num) {
    int right = W - 16;
    int tab = num != 0; /* a countdown keeps its digits still; the clock reads better proportional */
    if (!num)
        num = D.clock;
    if (num[0]) {
        int w = tab ? tab_width(num, 17) : tw(num, 17);
        if (tab)
            txt_tab(right - w, 22 - b_asc(17), num, 17, bp->grey);
        else
            b_text(right - w, 22, num, 17, bp->grey);
        right -= w + 12;
    }
    if (label && label[0] && !ui_toast_live())
        right -= b_text_r(right, 22, label, 13, bp->grey) + 12;
    if (ui_toast_live()) {
        b_lamp(20, 17, bp->sig);
        b_fit(32, 22, D.toast, 14, bp->ink, right - 32);
    } else if (!D.online) {
        b_lamp(20, 17, bp->off);
        b_text(32, 22, "getrennt", 14, bp->grey);
    } else if (lamp) {
        b_lamp(20, 17, lamp_col);
        b_fit(32, 22, left, 14, bp->ink, right - 32);
    } else {
        b_fit(16, 22, left, 14, bp->ink, right - 16);
    }
}

/* ---- tiles --------------------------------------------------------------- */
static int b_phase(int i) {
    const Feedback *f = &D.fb[i];
    uint32_t age = D.ms - f->since;
    if (f->phase == FB_OK && age > 2200)
        return FB_NONE;
    if ((f->phase == FB_ERR || f->phase == FB_OFFLINE) && age > 6000)
        return FB_NONE;
    return f->phase;
}
static int b_empty(int i) {
    return (ui_eq(D.tiles[i].state, "EMPTY") || !D.tiles[i].title[0]) && b_phase(i) == FB_NONE;
}
static void b_tile_rect(int i, int *x, int *y) {
    *x = B_X0 + (i % 2) * (B_TW + B_GAP);
    *y = B_TY0 + (i / 2) * (B_TH + B_GAP);
}
static int b_tiles_mask(void) {
    int m = 0;
    for (int i = 0; i < 4; i++)
        m |= b_empty(i) << i;
    return m;
}
static void b_build_tiles(void) {
    int m = b_tiles_mask(), x, y;
    box(0, 0, W, H, bp->bg);
    for (int i = 0; i < 4; i++)
        if (!(m >> i & 1)) {
            b_tile_rect(i, &x, &y);
            b_shadows(x, y, B_TW, B_TH, B_R, 4, 10);
        }
    for (int i = 0; i < 4; i++) {
        b_tile_rect(i, &x, &y);
        if (m >> i & 1)
            b_slot(x, y, B_TW, B_TH, B_R);
        else
            b_key(x, y, B_TW, B_TH, B_R);
    }
}
static unsigned b_lamp_of(const char *s) {
    if (!D.online)
        return ui_eq(s, "WAIT") || ui_eq(s, "WORK") || ui_eq(s, "APP") ? bp->off : 0;
    if (ui_eq(s, "WAIT"))
        return bp->sig;
    if (ui_eq(s, "WORK") || ui_eq(s, "APP"))
        return bp->gr;
    if (ui_eq(s, "OFF") || ui_eq(s, "ENDED"))
        return bp->off;
    return 0;
}
/* Feedback in a key's bottom line; returns 1 when it took the line. */
static int b_feedback(int i, int x, int base, int w) {
    const Feedback *f = &D.fb[i];
    int phase = b_phase(i);
    uint32_t age = D.ms - f->since;
    if (phase == FB_PENDING) {
        const char *s = age > 4000 ? "startet noch …" : "öffne …";
        b_text(x, base, s, 14, bp->ink);
        int tw0 = tw(s, 14), len = ui_motion() ? (int)(age % 1400) * tw0 / 1400 : tw0;
        box(x, base + 5, tw0, 2, bp->rule);
        box(x, base + 5, len, 2, bp->ink);
        return 1;
    }
    if (phase == FB_OK) {
        b_fit(x, base, f->title, 14, bp->gr, w);
        return 1;
    }
    if (phase == FB_ERR || phase == FB_OFFLINE) {
        /* the state in signal orange with the remedy beside it, or the state above the remedy when both do not fit */
        int tw0 = tw(f->title, 14), dw = f->detail[0] ? tw(f->detail, 13) : 0;
        if (dw && tw0 + 8 + dw > w) {
            b_fit(x, base - 18, f->title, 14, bp->sig, w);
            b_fit(x, base, f->detail, 13, bp->grey, w);
        } else {
            b_fit(x, base, f->title, 14, bp->sig, w);
            if (dw)
                b_text_r(x + w, base, f->detail, 13, bp->grey);
        }
        return 1;
    }
    return 0;
}
static void b_tile(int i) {
    int x, y;
    b_tile_rect(i, &x, &y);
    const Tile *t = &D.tiles[i];
    int phase = b_phase(i), pad = 14, base = y + 90;
    if (b_empty(i)) {
        if (D.pressed == i)
            b_pressed(x, y, B_TW, B_TH, B_R);
        b_text(x + pad, y + 30, "frei", 14, bp->grey);
        b_text(x + pad, base, "am Mac belegen", 13, bp->grey);
        return;
    }
    if (D.pressed == i)
        b_pressed(x, y, B_TW, B_TH, B_R);
    int dim = !D.online || ui_eq(t->state, "OFF") || ui_eq(t->state, "ENDED");
    unsigned lamp = phase == FB_OK ? bp->gr : phase == FB_NONE ? b_lamp_of(t->state) : 0;
    /* the app icon top right with the state as a badge on its corner; without one, the lamp alone */
    int ix = x + B_TW - B_ICON_IN - ICON_PX, iy = y + B_ICON_IN;
    int has_icon = icon_draw(ix, iy, t->icon, dim);
    if (has_icon && lamp)
        b_badge((ix + ICON_PX) * 16 - 24, (iy + ICON_PX) * 16 - 24, D.pressed == i ? bp->press : bp->key, lamp);
    else if (lamp)
        b_lamp(x + B_TW - 18, y + 20, lamp);
    int title_w = has_icon ? B_TW - pad - B_ICON_IN - ICON_PX - 8 : B_TW - 2 * pad - 16;
    ui_wrap(x + pad, y + 30 - b_asc(B_TITLE), t->title, B_TITLE, dim ? bp->grey : bp->ink, title_w, 20);
    if (b_feedback(i, x + pad, base, B_TW - 2 * pad))
        return;
    const char *word = D.online ? ui_state_word(t->state) : "";
    int ww = word[0] ? tw(word, 13) : 0;
    if (ww)
        b_text_r(x + B_TW - pad, base, word, 13, bp->grey);
    b_fit(x + pad, base, t->meta, 13, bp->grey, B_TW - 2 * pad - (ww ? ww + 12 : 0));
}
static void b_page_tiles(void) {
    b_layer(0x1000000 | D.night << 20 | b_tiles_mask(), b_build_tiles);
    int wait = ui_waiting(), work = 0;
    for (int i = 0; i < 4; i++)
        work += ui_eq(D.tiles[i].state, "WORK");
    char head[48], pg[24] = "";
    if (D.page == PAGE_SESSIONS) {
        if (D.session_pages > 1)
            snprintf(pg, sizeof pg, "%d/%d", D.bank, D.session_pages);
        b_top("Sitzungen", 0, 0, pg, 0);
    } else if (wait) {
        snprintf(head, sizeof head, "%d %s", wait, wait == 1 ? "wartet" : "warten");
        b_top(head, 1, bp->sig, 0, 0);
    } else if (work) {
        snprintf(head, sizeof head, "%d %s", work, work == 1 ? "arbeitet" : "arbeiten");
        b_top(head, 1, bp->gr, 0, 0);
    } else {
        b_top(D.date[0] ? D.date : "Alles ruhig", 0, 0, 0, 0);
    }
    for (int i = 0; i < 4; i++)
        b_tile(i);
}

/* ---- focus --------------------------------------------------------------- */
static int b_sel(void) {
    for (int k = 0; k < 4; k++)
        if (lengths[k] == D.f_minutes)
            return k;
    return 4;
}
static int b_round_cx(int k) { return B_X0 + 57 + k * 114; }
#define B_ROUND_CY 96
#define B_ROUND_R 44
static void b_build_choose(void) {
    int sel = b_sel();
    box(0, 0, W, H, bp->bg);
    for (int k = 0; k < 4; k++)
        b_round_shadow(b_round_cx(k), B_ROUND_CY, B_ROUND_R);
    for (int k = 0; k < 4; k++)
        b_round(b_round_cx(k), B_ROUND_CY, B_ROUND_R, k == sel, 0);
}
static void b_focus_choose(void) {
    int sel = b_sel();
    b_layer(0x2000000 | D.night << 20 | sel, b_build_choose);
    char v[24];
    b_dur(v, sizeof v, ui_today());
    char label[40];
    snprintf(label, sizeof label, "heute %s", v);
    b_top("Fokus", 0, 0, label, 0);
    for (int k = 0; k < 4; k++) {
        int cx = b_round_cx(k), down = D.pressed == ID_LENGTH + k;
        if (down)
            b_round(cx, B_ROUND_CY, B_ROUND_R, k == sel, 1);
        snprintf(v, sizeof v, "%d", lengths[k]);
        b_text_c(cx, B_ROUND_CY + 13, v, 32, k == sel ? bp->sig_ink : bp->ink);
        if (k == sel)
            b_text_c(cx, 167, b_length_names[k], 14, bp->ink);
        else
            b_text_c(cx, 167, b_length_names[k], 13, bp->grey);
    }
}

/* A numbered scale over total seconds, 448 px wide from x 16; ticks, numbers in minutes. */
static int b_scale_x16(int s, int total) { return 16 * 16 + (int)((long)s * 448 * 16 / total); }
static void b_scale(int y0, int total) {
    int minor = total <= 600 ? 30 : total <= 1800 ? 60 : total <= 3600 ? 120 : 180;
    int major = total <= 600 ? 60 : total <= 1800 ? 300 : total <= 3600 ? 600 : 900;
    box(16, y0 + 19, 448, 1, bp->rule);
    int end = b_scale_x16(total, total) >> 4;
    for (int s = 0; s <= total; s += minor) {
        int big = s % major == 0, x16 = b_scale_x16(s, total);
        if (s == total)
            break;
        if (big)
            b_vbar(x16, y0 + 8, 12, 21, bp->ink);
        else
            b_vbar(x16, y0 + 14, 6, 13, bp->grey);
        if (big) {
            char v[12];
            snprintf(v, sizeof v, "%d", s / 60);
            int x = x16 >> 4;
            if (!s)
                b_text(x, y0 + 38, v, 13, bp->grey);
            else if (end - x > 30)
                b_text_c(x, y0 + 38, v, 13, bp->grey);
        }
    }
    char v[12];
    snprintf(v, sizeof v, "%d", total / 60);
    b_vbar(b_scale_x16(total, total) - 10, y0 + 8, 12, 21, bp->ink);
    b_text_r(W - 16, y0 + 38, v, 13, bp->grey);
}
/* Progress along the scale: a bar on the rule and a needle. */
static void b_needle(int y0, int done, int total, unsigned c, int bar) {
    int x16 = b_scale_x16(done, total);
    if (x16 < 16 * 16 + 20)
        x16 = 16 * 16 + 20;
    if (bar && (x16 >> 4) - 16 > 3)
        box(16, y0 + 18, (x16 >> 4) - 16, 3, c);
    b_vbar(x16, y0 + 2, 24, 40, c);
}
static int b_run_total(void) { return D.f_total > 0 ? D.f_total : 1; }
static void b_build_run(void) {
    box(0, 0, W, H, bp->bg);
    b_scale(B_SCALE_Y, b_run_total());
    for (int k = 0; k < 2; k++) {
        int x = B_X0 + k * (B_TW + B_GAP);
        b_shadows(x, B_PILL_Y, B_TW, B_PILL_H, B_PILL_H / 2, 3, 8);
        b_pill(x, B_PILL_Y, B_TW, B_PILL_H);
    }
}
static void b_focus_run(void) {
    int running = D.f_state == F_RUNNING, total = b_run_total();
    b_layer(0x3000000 | D.night << 20 | (total & 0xffff), b_build_run);
    char v[32], label[48];
    b_dur(v, sizeof v, ui_today());
    snprintf(label, sizeof label, "heute %s", v);
    if (running) {
        snprintf(v, sizeof v, "Fokus %d min", (D.f_total + 30) / 60);
        b_top(v, 1, bp->sig, label, 0);
    } else {
        snprintf(v, sizeof v, "Fokus %d min · angehalten", (D.f_total + 30) / 60);
        b_top(v, 1, bp->off, label, 0);
    }
    char t[12];
    ui_mmss(t, sizeof t, D.f_left);
    b_text(12, 118, t, 100, running ? bp->ink : bp->grey);

    int wait = ui_waiting(), r = W - 16;
    if (running && D.f_end_known) {
        b_text_r(r, 59, "bis", 13, bp->grey);
        b_text_r(r, 82, D.f_end, 22, bp->ink);
    }
    b_text_r(r, 109, "danach", 13, bp->grey);
    if (wait) {
        snprintf(v, sizeof v, "%d %s", wait, wait == 1 ? "wartet" : "warten");
        b_text_r(r, 129, v, 14, bp->ink);
    } else {
        b_text_r(r, 129, "nichts", 14, bp->grey);
    }
    b_needle(B_SCALE_Y, total - D.f_left, total, running ? bp->sig : bp->grey, 1);

    int px = B_X0, fx = B_X0 + B_TW + B_GAP, mid = B_PILL_Y + 26;
    if (D.pressed == ID_PAUSE)
        b_pressed(px, B_PILL_Y, B_TW, B_PILL_H, B_PILL_H / 2);
    b_text_c(px + B_TW / 2, mid, running ? "Anhalten" : "Weiter", 14, bp->ink);
    int down = D.pressed == ID_FINISH;
    if (down) {
        b_pressed(fx, B_PILL_Y, B_TW, B_PILL_H, B_PILL_H / 2);
        b_text_c(fx + B_TW / 2, mid - 3, "halten …", 14, bp->ink);
        int tw0 = 96, x0 = fx + (B_TW - tw0) / 2;
        box(x0, B_PILL_Y + 30, tw0, 2, bp->rule);
        box(x0, B_PILL_Y + 30, tw0 * D.f_hold / 1000, 2, bp->ink);
    } else {
        b_text_c(fx + B_TW / 2, mid, "Fertig halten", 14, bp->ink);
    }
}

static void b_build_break(void) {
    box(0, 0, W, H, bp->bg);
    int w = B_TW, h = H - 12 - B_BREAK_Y;
    if (break_waits) {
        for (int k = 0; k < break_waits; k++)
            b_shadows(B_X0 + k * (w + B_GAP), B_BREAK_Y, w, h, B_R, 4, 10);
        for (int k = 0; k < break_waits; k++)
            b_key(B_X0 + k * (w + B_GAP), B_BREAK_Y, w, h, B_R);
    } else {
        b_scale(B_SCALE_Y, D.f_total > 0 ? D.f_total : 300);
        for (int k = 0; k < 2; k++) {
            int x = B_X0 + k * (B_TW + B_GAP);
            b_shadows(x, B_PILL_Y, B_TW, B_PILL_H, B_PILL_H / 2, 3, 8);
            b_pill(x, B_PILL_Y, B_TW, B_PILL_H);
        }
    }
}
static void b_focus_break(void) {
    break_waits = 0;
    for (int i = 0; i < 4 && break_waits < 2; i++)
        if (ui_eq(D.tiles[i].state, "WAIT") && D.online)
            break_wait[break_waits++] = i;
    int total = D.f_total > 0 ? D.f_total : 300;
    b_layer(0x4000000 | D.night << 20 | break_waits << 16 | (total & 0xffff), b_build_break);
    char v[48], t[12];
    snprintf(v, sizeof v, "%d min geschafft", D.f_last > 0 ? D.f_last : D.f_minutes);
    ui_mmss(t, sizeof t, D.f_left);
    b_top(v, 1, bp->gr, "Pause", t);
    ui_wrap(16, 64 - b_asc(28), ui_break_line(), 28, bp->ink, 300, 32);

    int w = B_TW, h = H - 12 - B_BREAK_Y;
    if (break_waits) {
        for (int k = 0; k < break_waits; k++) {
            int x = B_X0 + k * (w + B_GAP), y = B_BREAK_Y, ti = break_wait[k];
            if (D.pressed == ID_WAITING + k)
                b_pressed(x, y, w, h, B_R);
            int phase = b_phase(ti);
            if (phase == FB_NONE || phase == FB_OK)
                b_lamp(x + w - 18, y + 20, phase == FB_OK ? bp->gr : bp->sig);
            ui_wrap(x + 14, y + 26 - b_asc(16), D.tiles[ti].title, 16, bp->ink, w - 44, 19);
            if (!b_feedback(ti, x + 14, y + h - 14, w - 28)) {
                b_text(x + 14, y + h - 14, "hat gewartet", 13, bp->grey);
                b_text_r(x + w - 14, y + h - 14, "holen", 14, bp->ink);
            }
        }
    } else {
        b_needle(B_SCALE_Y, total - D.f_left, total, bp->ink, 1);
        int nx = B_X0, ex = B_X0 + B_TW + B_GAP, mid = B_PILL_Y + 26;
        if (D.pressed == ID_NEXT)
            b_pressed(nx, B_PILL_Y, B_TW, B_PILL_H, B_PILL_H / 2);
        if (D.pressed == ID_ENDBREAK)
            b_pressed(ex, B_PILL_Y, B_TW, B_PILL_H, B_PILL_H / 2);
        snprintf(v, sizeof v, "Nächster Block · %d min", D.f_minutes);
        b_text_c(nx + B_TW / 2, mid, v, 14, bp->ink);
        b_text_c(ex + B_TW / 2, mid, "Pause beenden", 14, bp->ink);
    }
}
static void b_page_focus(void) {
    if (D.f_break && D.f_state == F_RUNNING)
        b_focus_break();
    else if (ui_focus_active())
        b_focus_run();
    else
        b_focus_choose();
}

/* ---- clock --------------------------------------------------------------- */
static void b_build_dial(void) {
    int cx = B_DIAL_CX * 16, cy = B_DIAL_CY * 16, R = B_DIAL_R;
    box(0, 0, W, H, bp->bg);
    b_disc(cx, cy + 32, (R + 4) * 16, bp->sh, bp->sh2_a);
    b_disc(cx, cy, (R + 4) * 16, bp->face, 256);
    for (int i = 0; i < 60; i++) {
        int a = i * 4096 / 60, big = i % 5 == 0, r1 = (R - (big ? 18 : 7)) * 16, r2 = (R - 4) * 16;
        int s = b_sin(a), c = b_cos(a);
        b_bar(cx + s * r1 / 255, cy - c * r1 / 255, cx + s * r2 / 255, cy - c * r2 / 255, big ? 54 : 16, bp->ink);
    }
}
static void b_hand(int a, int len, int tail, int w16, unsigned col) {
    int cx = B_DIAL_CX * 16, cy = B_DIAL_CY * 16, s = b_sin(a), c = b_cos(a);
    b_bar(cx - s * tail * 16 / 255, cy + c * tail * 16 / 255, cx + s * len * 16 / 255, cy - c * len * 16 / 255, w16, col);
}
/* Milliseconds into the current minute. */
static int b_sec_ms(void) {
    int ms = (int)((D.ms - b_minute_at) % 60000u);
    return D.reduce_motion ? ms / 1000 * 1000 : ms;
}
static int b_clock_valid(void) {
    const char *c = D.clock;
    return c[0] >= '0' && c[0] <= '2' && c[1] >= '0' && c[1] <= '9' && c[2] == ':' && c[3] >= '0' && c[3] <= '5' &&
           c[4] >= '0' && c[4] <= '9';
}
/* Bottom right: what was focused today, or the running block. Two lines or one. */
/* the host sends "Do, 10. Dezember"; the clock spells the weekday out */
static const char *b_weekday(void) {
    static const char *const shortn[] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
    static const char *const longn[] = {"Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"};
    static char raw[16];
    const char *comma = strchr(D.date, ',');
    int n = comma ? (int)(comma - D.date) : (int)strlen(D.date);
    for (int i = 0; i < 7; i++)
        if (n == 2 && !strncmp(D.date, shortn[i], 2))
            return longn[i];
    snprintf(raw, sizeof raw, "%.*s", n, D.date);
    return raw;
}
static void b_clock_focus(int two_lines) {
    char v[16];
    int r = W - 16;
    if (ui_focus_active() && !D.f_break) {
        int run = D.f_state == F_RUNNING;
        ui_mmss(v, sizeof v, D.f_left);
        const char *w = run ? "fokus" : "angehalten";
        if (two_lines) {
            int lw = tw(w, 13);
            b_text_r(r, 234, w, 13, bp->grey);
            b_lamp(r - lw - 10, 230, run ? bp->sig : bp->off);
            int nw = tab_width(v, 17);
            txt_tab(r - nw, 253 - b_asc(17), v, 17, bp->ink);
        } else {
            int nw = tab_width(v, 13);
            txt_tab(r - nw, 255 - b_asc(13), v, 13, bp->ink);
            int lw = b_text_r(r - nw - 5, 255, w, 13, bp->grey);
            b_lamp(r - nw - 5 - lw - 10, 251, run ? bp->sig : bp->off);
        }
        return;
    }
    /* idle: the clock shows only time and date */
}
static void b_offline_mark(void) {
    if (!D.online) {
        b_lamp(20, 17, bp->off);
        b_text(32, 22, "getrennt", 13, bp->grey);
    }
}
static void b_clock_hands(void) {
    b_layer(0x5000000 | D.night << 20, b_build_dial);
    if (b_clock_valid()) {
        int h = (D.clock[0] - '0') * 10 + D.clock[1] - '0', m = (D.clock[3] - '0') * 10 + D.clock[4] - '0';
        int ms = b_sec_ms();
        int ma = (m * 1000 + ms / 60) * 4096 / 60000;
        int ha = ((h % 12) * 60 + m) * 4096 / 720 + ms * 4096 / 60000 / 720;
        b_hand(ha, 60, 12, 112, bp->ink);
        b_hand(ma, 92, 14, 72, bp->ink);
        b_hand(ms * 4096 / 60000, 96, 26, 26, bp->yel);
        b_disc(B_DIAL_CX * 16, B_DIAL_CY * 16, 88, bp->yel, 256);
    }
    /* the date in two lines: weekday, then day and month */
    const char *comma = strchr(D.date, ',');
    b_fit(16, 234, b_weekday(), 14, bp->ink, 150);
    if (comma)
        b_fit(16, 253, comma + 2, 13, bp->grey, 150);
    b_clock_focus(1);
    b_offline_mark();
}
static void b_clock_digits(void) {
    box(0, 0, W, H, bp->bg);
    if (b_clock_valid() || D.clock[0])
        b_text_c(W / 2, 160, D.clock, 136, bp->ink);
    int sec = b_clock_valid() ? b_sec_ms() / 1000 : -1;
    for (int i = 0; i <= 60; i++) {
        int big = i % 15 == 0, x16 = 16 * 16 + i * 448 * 16 / 60;
        b_vbar(x16, big ? 198 : 204, big ? 12 : 6, big ? 21 : 14, i <= sec ? bp->ink : bp->off);
    }
    if (sec >= 0)
        b_disc(16 * 16 + sec * 448 * 16 / 60, 218 * 16, 48, bp->yel, 256);
    char line[48];
    const char *comma = strchr(D.date, ',');
    snprintf(line, sizeof line, "%s%s", b_weekday(), comma ? comma : "");
    b_fit(16, 255, line, 13, bp->grey, 240);
    b_clock_focus(0);
    b_offline_mark();
}
static void b_clock_page(void) {
    if (D.face == 1)
        b_clock_digits();
    else
        b_clock_hands();
}

/* ---- music --------------------------------------------------------------- */
/* Large cover on the left, words, a time scale and three keys on the right. Behind the cover a soft
   glow in two of its colours drifts slowly while a track plays: the motion the deck draws itself. */
#define B_CX 16
#define B_CY 40
#define B_MX 232 /* right column */
#define B_MW 232
#define B_MSCALE_Y 168
#define B_MKEY_Y 200
#define B_MKEY_H 40
#define B_MKEY_SIDE 56
static int b_music_live(void) { return D.online && (D.m_state == M_PLAY || D.m_state == M_PAUSE); }
static int b_music_pos(void) {
    int pos = D.m_pos + (D.m_state == M_PLAY ? (int)(D.ms - D.m_at) : 0);
    return pos < 0 ? 0 : pos > D.m_dur ? D.m_dur : pos;
}
static unsigned b_565(uint16_t v) {
    unsigned r = v >> 11, g = v >> 5 & 63, b = v & 31;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
/* Take a new cover: remember it and pick two colours for the glow, the most colourful block means
   of a 4 x 4 grid that differ in hue. A grey cover glows in the ground's own grey. */
static void music_cover(const volatile uint16_t *px, int id) {
    unsigned mean[16];
    int sat[16];
    for (int k = 0; k < 16; k++) {
        unsigned r = 0, g = 0, b = 0, n = 0;
        int x0 = (k & 3) * M_COVER / 4, y0 = (k >> 2) * M_COVER / 4;
        for (int y = y0; y < y0 + M_COVER / 4; y += 5)
            for (int x = x0; x < x0 + M_COVER / 4; x += 5, n++) {
                unsigned c = b_565(px[y * M_COVER + x]);
                r += c >> 16, g += c >> 8 & 255, b += c & 255;
            }
        r /= n, g /= n, b /= n;
        mean[k] = r << 16 | g << 8 | b;
        int hi = r > g ? (r > b ? r : b) : (g > b ? g : b), lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
        sat[k] = (hi - lo) * 2 + hi / 2;
    }
    int a = 0, b = -1;
    for (int k = 1; k < 16; k++)
        if (sat[k] > sat[a])
            a = k;
    for (int k = 0; k < 16; k++) {
        unsigned p = mean[a], q = mean[k];
        int d = abs((int)(p >> 16) - (int)(q >> 16)) + abs((int)(p >> 8 & 255) - (int)(q >> 8 & 255)) +
                abs((int)(p & 255) - (int)(q & 255));
        if (k != a && d > 90 && (b < 0 || sat[k] > sat[b]))
            b = k;
    }
    D.m_tint[0] = mean[a];
    D.m_tint[1] = b < 0 ? mix(mean[a], 0xFFFFFFu, 90) : mean[b];
    D.m_cover = px;
    D.m_cover_id = id;
}
/* A coloured glow around a rounded rectangle, moved by (ox, oy) in 1/16 px; skips what it covers. */
static void b_glow(int x, int y, int w, int h, int r, int ox, int oy, int sigma16, unsigned c, int a) {
    int ext = (sigma16 * 3 + abs(ox) + abs(oy) + 15) / 16 + 1, inv = 4096 / sigma16;
    for (int j = y - ext; j < y + h + ext; j++) {
        if (j < 0 || j >= H)
            continue;
        int inner = j >= y + r && j < y + h - r;
        for (int i = x - ext; i < x + w + ext; i++) {
            if (i < 0 || i >= W)
                continue;
            if (inner && i == x) {
                i = x + w - 1;
                continue;
            }
            int al = b_phi(b_sdf(i * 16 + 8 - ox, j * 16 + 8 - oy, x, y, w, h, r) * inv >> 8) * a >> 8;
            if (al > 0)
                blend(i, j, c, (unsigned)al);
        }
    }
}
/* Filled triangle in 1/16 px, 4 x 4 samples a pixel. */
static void b_tri(int ax, int ay, int bx, int by, int cx, int cy, unsigned c) {
    int x0 = (ax < bx ? (ax < cx ? ax : cx) : (bx < cx ? bx : cx)) >> 4;
    int x1 = (ax > bx ? (ax > cx ? ax : cx) : (bx > cx ? bx : cx)) >> 4;
    int y0 = (ay < by ? (ay < cy ? ay : cy) : (by < cy ? by : cy)) >> 4;
    int y1 = (ay > by ? (ay > cy ? ay : cy) : (by > cy ? by : cy)) >> 4;
    int area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax), s = area < 0 ? -1 : 1;
    for (int j = y0; j <= y1; j++)
        for (int i = x0; i <= x1; i++) {
            int n = 0;
            for (int sy = 2; sy < 16; sy += 4)
                for (int sx = 2; sx < 16; sx += 4) {
                    int px = i * 16 + sx, py = j * 16 + sy;
                    int e0 = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * s;
                    int e1 = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * s;
                    int e2 = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * s;
                    n += e0 >= 0 && e1 >= 0 && e2 >= 0;
                }
            if (n)
                blend(i, j, c, (unsigned)(n * 16 > 255 ? 255 : n * 16));
        }
}
/* Player symbols, 16 px, centred on (cx, cy): 0 previous, 1 play, 2 pause, 3 next. */
static void b_symbol(int kind, int cx, int cy, unsigned c) {
    int x = cx * 16, y = cy * 16;
    if (kind == 1) {
        b_tri(x - 80, y - 104, x - 80, y + 104, x + 96, y, c);
    } else if (kind == 2) {
        b_vbar(x - 56, cy - 7, 14, 48, c);
        b_vbar(x + 56, cy - 7, 14, 48, c);
    } else {
        int d = kind == 0 ? -1 : 1;
        b_vbar(x + d * 88, cy - 7, 14, 32, c);
        b_tri(x - d * 88, y - 104, x - d * 88, y + 104, x + d * 64, y, c);
    }
}
static int b_mkey_x(int k) { return k == 0 ? B_MX : k == 1 ? B_MX + B_MKEY_SIDE + 8 : B_MX + B_MW - B_MKEY_SIDE; }
static int b_mkey_w(int k) { return k == 1 ? B_MW - 2 * B_MKEY_SIDE - 16 : B_MKEY_SIDE; }
#define B_MOPEN_X 140
#define B_MOPEN_Y 180
#define B_MOPEN_W 200
/* Minor ticks every 10, 30 or 60 s, major ones every minute or five. */
static void b_music_steps(int dur_s, int *minor, int *major) {
    *minor = dur_s <= 240 ? 10 : dur_s <= 600 ? 30 : 60;
    *major = dur_s <= 900 ? 60 : 300;
}
static void b_build_music(void) {
    box(0, 0, W, H, bp->bg);
    if (!b_music_live()) {
        if (D.online) {
            b_shadows(B_MOPEN_X, B_MOPEN_Y, B_MOPEN_W, B_MKEY_H, B_MKEY_H / 2, 3, 8);
            b_pill(B_MOPEN_X, B_MOPEN_Y, B_MOPEN_W, B_MKEY_H);
        }
        return;
    }
    b_shadows(B_CX, B_CY, M_COVER, M_COVER, 6, 3, 8);
    int dur = D.m_dur / 1000 > 0 ? D.m_dur / 1000 : 1, minor, major;
    b_music_steps(dur, &minor, &major);
    box(B_MX, B_MSCALE_Y, B_MW, 1, bp->rule);
    for (int s = 0; s <= dur; s += minor) {
        int x = B_MX + (int)((long)s * B_MW / dur), big = s % major == 0;
        box(x, B_MSCALE_Y - (big ? 9 : 5), 1, big ? 9 : 5, big ? bp->ink : bp->grey);
    }
    for (int k = 0; k < 3; k++) {
        b_shadows(b_mkey_x(k), B_MKEY_Y, b_mkey_w(k), B_MKEY_H, B_MKEY_H / 2, 3, 8);
        b_pill(b_mkey_x(k), B_MKEY_Y, b_mkey_w(k), B_MKEY_H);
    }
}
static void b_music_idle(void) {
    const char *head = !D.online ? "Mac getrennt" : D.m_state == M_STOP ? "Nichts läuft" : "Spotify ist geschlossen";
    b_text_c(W / 2, 112, head, 18, bp->ink);
    if (!D.online)
        return;
    b_text_c(W / 2, 140, "Ein Tipp öffnet Spotify am Mac und spielt weiter.", 13, bp->grey);
    if (D.pressed == ID_MEDIA + 3)
        b_pressed(B_MOPEN_X, B_MOPEN_Y, B_MOPEN_W, B_MKEY_H, B_MKEY_H / 2);
    int w = tw("Weiter hören", 14), x = B_MOPEN_X + (B_MOPEN_W - w - 24) / 2;
    b_symbol(1, x + 7, B_MOPEN_Y + 20, bp->ink);
    b_text(x + 24, B_MOPEN_Y + 26, "Weiter hören", 14, bp->ink);
}
static void b_cover(void) {
    if (!D.m_cover || D.m_cover_id != D.m_art) {
        rounded(B_CX, B_CY, M_COVER, M_COVER, 6, bp->lo);
        b_disc((B_CX + M_COVER / 2) * 16, (B_CY + M_COVER / 2) * 16, 40 * 16, bp->rule, 16);
        b_disc((B_CX + M_COVER / 2) * 16, (B_CY + M_COVER / 2) * 16, 6 * 16, bp->lo, 16);
        return;
    }
    const volatile uint32_t *src = (const volatile uint32_t *)D.m_cover; /* two pixels a read */
    for (int j = 0; j < M_COVER; j++) {
        /* the panel is mounted upside down: x runs backwards in memory, as in dot() */
        uint32_t *p = surface + (H - 1 - (B_CY + j)) * W + W - 1 - B_CX;
        for (int i = 0; i < M_COVER; i += 2) {
            uint32_t two = src[(j * M_COVER + i) / 2];
            p[-i] = 0xff000000u | b_565((uint16_t)two);
            p[-i - 1] = 0xff000000u | b_565((uint16_t)(two >> 16));
        }
        if (j < 6 || j >= M_COVER - 6) /* round the corners against the ground */
            for (int i = 0; i < 6; i++) {
                unsigned cv = (unsigned)ui_cover(i, j, M_COVER, M_COVER, 6) * 16;
                p[-i] = 0xff000000u | mix(bp->bg, p[-i], cv);
                p[-(M_COVER - 1 - i)] = 0xff000000u | mix(bp->bg, p[-(M_COVER - 1 - i)], cv);
            }
    }
}
static void b_page_music(void) {
    int live = b_music_live(), dur_s = D.m_dur / 1000;
    b_layer(0x5000000 | D.night << 20 | live << 19 | D.online << 18 | (dur_s & 0xffff), b_build_music);
    b_top("Spotify", 1, D.m_state == M_PLAY && D.online ? bp->gr : bp->off, D.m_state == M_PAUSE ? "pausiert" : 0, 0);
    if (!live) {
        b_music_idle();
        return;
    }
    if (D.m_cover && D.m_cover_id == D.m_art) {
        /* drift on a 12 s loop, the colour on a 31 s one; still when paused or motion is reduced */
        int moving = D.m_state == M_PLAY && ui_motion();
        int t = moving ? (int)(D.ms % 12000u) * 4096 / 12000 : 0, u = moving ? (int)(D.ms % 31000u) * 4096 / 31000 : 0;
        int ox = b_sin(t) * 96 / 255, oy = b_cos(t * 2) * 64 / 255;
        unsigned c = mix(D.m_tint[0], D.m_tint[1], (unsigned)(b_sin(u) + 255) / 2);
        int a = (D.night ? 150 : 110) + (moving ? b_sin(t * 3) * 30 / 255 : 0);
        b_glow(B_CX, B_CY, M_COVER, M_COVER, 6, ox, 32 + oy, 14 * 16, c, D.m_state == M_PLAY ? a : a * 2 / 3);
    }
    b_cover();

    int lines = ui_wrap(B_MX, B_CY + 4, D.m_title, 18, bp->ink, B_MW, 22);
    int base = B_CY + 4 + lines * 22 + 16;
    b_fit(B_MX, base, D.m_artist, 15, bp->ink, B_MW);
    if (D.m_album[0] && lines < 3)
        b_fit(B_MX, base + 19, D.m_album, 13, bp->grey, B_MW);

    int pos = b_music_pos(), dur = D.m_dur > 0 ? D.m_dur : 1;
    int x16 = B_MX * 16 + (int)((long long)pos * B_MW * 16 / dur);
    if ((x16 >> 4) > B_MX)
        box(B_MX, B_MSCALE_Y - 1, (x16 >> 4) - B_MX, 3, bp->ink);
    b_vbar(x16, B_MSCALE_Y - 12, 17, 32, D.m_state == M_PLAY ? bp->sig : bp->grey);
    char t[12];
    ui_mmss(t, sizeof t, pos / 1000);
    b_text(B_MX, B_MSCALE_Y + 8 + b_asc(17), t, 17, bp->grey);
    ui_mmss(t, sizeof t, D.m_dur / 1000);
    b_text_r(B_MX + B_MW, B_MSCALE_Y + 8 + b_asc(17), t, 17, bp->grey);

    for (int k = 0; k < 3; k++) {
        int x = b_mkey_x(k), w = b_mkey_w(k), cy = B_MKEY_Y + B_MKEY_H / 2;
        if (D.pressed == ID_MEDIA + k)
            b_pressed(x, B_MKEY_Y, w, B_MKEY_H, B_MKEY_H / 2);
        if (k != 1) {
            b_symbol(k ? 3 : 0, x + w / 2, cy, bp->ink);
            continue;
        }
        const char *label = D.m_state == M_PLAY ? "Pause" : "Abspielen";
        int lw = tw(label, 14), lx = x + (w - lw - 22) / 2;
        b_symbol(D.m_state == M_PLAY ? 2 : 1, lx + 7, cy, bp->ink);
        b_text(lx + 22, cy + 6, label, 14, bp->ink);
    }
}
static int b_music_hit(int x, int y) {
    if (!b_music_live())
        return D.online && x >= B_MOPEN_X - 8 && x < B_MOPEN_X + B_MOPEN_W + 8 && y >= B_MOPEN_Y - 12 &&
                       y < B_MOPEN_Y + B_MKEY_H + 8
                   ? ID_MEDIA + 3
                   : -1;
    if (y < B_MKEY_Y - 12 || x < B_MX - 8)
        return -1;
    for (int k = 0; k < 3; k++)
        if (x < b_mkey_x(k) + b_mkey_w(k) + 4)
            return ID_MEDIA + k;
    return ID_MEDIA + 2;
}

/* ---- touch targets: the layout above is the only place they are defined ---- */
static int braun_hit(int x, int y) {
    if (D.page == PAGE_AMBIENT)
        return -1;
    int break_shown = D.page == PAGE_FOCUS && D.f_break && D.f_state == F_RUNNING;
    int run_shown = D.page == PAGE_FOCUS && ui_focus_active() && !break_shown;
    if (y >= B_DOTS_Y - 10 && !run_shown && !break_shown)
        return ID_DOT + (x * PAGE_COUNT / W);
    if (D.page == PAGE_MUSIC)
        return b_music_hit(x, y);
    if (D.page == PAGE_START || D.page == PAGE_SESSIONS) {
        if (y < B_TY0 - B_GAP / 2)
            return -1;
        for (int i = 0; i < 4; i++) {
            int tx, ty;
            b_tile_rect(i, &tx, &ty);
            if (x >= tx - B_GAP / 2 && x < tx + B_TW + B_GAP / 2 && y >= ty - B_GAP / 2 && y < ty + B_TH + B_GAP / 2)
                return i;
        }
        return -1;
    }
    if (D.page != PAGE_FOCUS)
        return -1;
    int half = x < W / 2 ? 0 : 1;
    if (break_shown) {
        if (break_waits)
            return y >= B_BREAK_Y - 4 && half < break_waits ? ID_WAITING + half : -1;
        return y >= B_PILL_Y - 8 ? (half ? ID_ENDBREAK : ID_NEXT) : -1;
    }
    if (run_shown) {
        if (y >= B_PILL_Y - 8)
            return half ? ID_FINISH : ID_PAUSE;
        return y >= 32 && y < 136 && x < 300 ? ID_PAUSE : -1;
    }
    if (y >= 40 && y < 184) {
        int k = (x - B_X0) / 114;
        return ID_LENGTH + (k < 0 ? 0 : k > 3 ? 3 : k);
    }
    return -1;
}

static void braun_paint_page(int page) {
    bp = &b_pals[D.night ? 1 : 0];
    if (page == PAGE_AMBIENT) {
        b_clock_page();
        return;
    }
    if (page == PAGE_FOCUS)
        b_page_focus();
    else if (page == PAGE_MUSIC)
        b_page_music();
    else
        b_page_tiles();
    if (!(page == PAGE_FOCUS && (ui_focus_active() || (D.f_break && D.f_state == F_RUNNING))))
        b_dots(page);
}
