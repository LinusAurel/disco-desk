static unsigned amb_mix(unsigned a, unsigned b, int t) {
    int ra = (int)((a >> 16) & 255u), ga = (int)((a >> 8) & 255u), ba = (int)(a & 255u);
    int rb = (int)((b >> 16) & 255u), gb = (int)((b >> 8) & 255u), bb = (int)(b & 255u);
    if (t < 0)
        t = 0;
    if (t > 255)
        t = 255;
    ra += (rb - ra) * t / 255;
    ga += (gb - ga) * t / 255;
    ba += (bb - ba) * t / 255;
    return ((unsigned)ra << 16) | ((unsigned)ga << 8) | (unsigned)ba;
}

static const unsigned AMB_NAVY = 0x0E1423u;
static const unsigned AMB_AMBER = 0xFFB842u;
static const unsigned AMB_JADE = 0x3DBE9Au;
static const unsigned AMB_ICE = 0xA6D9EBu;
static const unsigned AMB_COPPER = 0xC2703Au;

enum { AMB_W = 480, AMB_H = 272, AMB_MAXSEG = 2500, AMB_OCX = 240, AMB_OCY = 138, AMB_PR = 44 };

static int amb_nseg;

static void amb_ln(int x0, int y0, int x1, int y1, unsigned c) {
    if (amb_nseg >= AMB_MAXSEG)
        return;
    amb_nseg++;
    ln(x0, y0, x1, y1, c);
}

static int amb_s(int p) { return sin8(p & 255); }
static int amb_c(int p) { return sin8((p + 64) & 255); }
static int amb_abs(int v) { return v < 0 ? -v : v; }

static unsigned amb_hash(unsigned n) {
    n ^= n >> 16;
    n *= 0x7FEB352Du;
    n ^= n >> 15;
    n *= 0x846CA68Bu;
    n ^= n >> 16;
    return n;
}

static int amb_isqrt(int v) {
    int r = 0, b = 1 << 30;
    if (v <= 0)
        return 0;
    while (b > v)
        b >>= 2;
    while (b) {
        if (v >= r + b) {
            v -= r + b;
            r = (r >> 1) + b;
        } else
            r >>= 1;
        b >>= 2;
    }
    return r;
}

static void amb_stars(int n, unsigned seed, int ymax, unsigned tick, unsigned base) {
    int i;
    for (i = 0; i < n; i++) {
        unsigned h = amb_hash(seed * 0x9E3779B9u + (unsigned)i * 0x85EBCA6Bu);
        int x = (int)(h % 480u), y = (int)((h >> 9) % (unsigned)ymax);
        int tw = amb_s((int)((tick * (1u + ((h >> 27) & 3u))) & 255u) + (int)((h >> 12) & 255u));
        int b = 28 + (int)((h >> 20) & 63u) + tw * 30 / 255;
        if (b < 12)
            b = 12;
        dot(x, y, amb_mix(base, AMB_ICE, b));
        if (((h >> 5) & 15u) == 0u) {
            unsigned c2 = amb_mix(base, AMB_ICE, b / 2);
            dot(x + 1, y, c2);
            dot(x - 1, y, c2);
            dot(x, y + 1, c2);
            dot(x, y - 1, c2);
            dot(x, y, amb_mix(base, 0xFFFFFFu, b + 70));
        }
    }
}

/* ---------------- Orbit ---------------- */

static void amb_ept(int a, int b, int t, int cr, int sr, int *x, int *y) {
    int ex = a * amb_c(t) / 255, ey = b * amb_s(t) / 255;
    *x = AMB_OCX + (ex * cr - ey * sr) / 255;
    *y = AMB_OCY + (ex * sr + ey * cr) / 255;
}

static void amb_ring(int a, int b, int rot, unsigned col, int ifr, int ibk, int front, int glint, int dash,
                     int heavy) {
    int cr = amb_c(rot), sr = amb_s(rot), t, x0, y0, x1, y1;
    amb_ept(a, b, 0, cr, sr, &x0, &y0);
    for (t = 0; t < 256; t += 4) {
        int fr = amb_s(t + 2) >= 0, in, d;
        amb_ept(a, b, t + 4, cr, sr, &x1, &y1);
        if (fr == front && !(dash && (t & 8))) {
            in = fr ? ifr : ibk;
            d = (t + 2 - glint) & 255;
            if (d > 128)
                d = 256 - d;
            if (d < 28)
                in += (28 - d) * (fr ? 5 : 2);
            amb_ln(x0, y0, x1, y1, amb_mix(AMB_NAVY, col, in));
            if (heavy && fr)
                amb_ln(x0, y0 + 1, x1, y1 + 1, amb_mix(AMB_NAVY, col, in * 2 / 3));
        }
        x0 = x1;
        y0 = y1;
    }
}

static void amb_ticks(int a, int b, int rot, int front, int spin) {
    int cr = amb_c(rot), sr = amb_s(rot), t;
    for (t = 0; t < 256; t += 8) {
        int tt = t + spin, fr = amb_s(tt) >= 0, major = (t & 31) == 0, l = major ? 11 : 5, x0, y0, x1, y1;
        unsigned c;
        if (fr != front)
            continue;
        amb_ept(a, b, tt, cr, sr, &x0, &y0);
        amb_ept(a + l, b + l * b / a, tt, cr, sr, &x1, &y1);
        c = major ? amb_mix(AMB_NAVY, AMB_AMBER, fr ? 170 : 60) : amb_mix(AMB_NAVY, AMB_ICE, fr ? 90 : 35);
        amb_ln(x0, y0, x1, y1, c);
    }
}

static void amb_sat(int a, int b, int rot, int ph, unsigned col, int front, int dir, int sz) {
    int cr = amb_c(rot), sr = amb_s(rot), k, x0, y0, x1, y1, fr;
    amb_ept(a, b, ph, cr, sr, &x0, &y0);
    for (k = 1; k <= 12; k++) {
        int p = ph - dir * k * 3, in;
        amb_ept(a, b, p, cr, sr, &x1, &y1);
        fr = amb_s(p + dir) >= 0;
        if (fr == front) {
            in = (13 - k) * 16;
            if (!fr)
                in /= 2;
            amb_ln(x0, y0, x1, y1, amb_mix(AMB_NAVY, col, in));
        }
        x0 = x1;
        y0 = y1;
    }
    fr = amb_s(ph) >= 0;
    if (fr == front) {
        amb_ept(a, b, ph, cr, sr, &x0, &y0);
        rounded(x0 - sz / 2, y0 - sz / 2, sz, sz, sz / 2, amb_mix(AMB_NAVY, col, fr ? 255 : 110));
        if (fr)
            dot(x0, y0, amb_mix(col, 0xFFFFFFu, 120));
    }
}

static void amb_planet(unsigned tick) {
    int r = AMB_PR, dy, t, x0, y0, x1, y1;
    int lit = 70 + amb_s((int)(tick / 6)) * 28 / 255;
    for (dy = -r; dy <= r; dy++) {
        int hw = amb_isqrt(r * r - dy * dy), y = AMB_OCY + dy, xl = AMB_OCX - hw, xr = AMB_OCX + hw;
        int top = (r - dy) * 255 / (2 * r), k = 70 + top * 185 / 255, w = hw * 2 * lit / 255;
        unsigned body = amb_mix(0x0A0E19u, 0x1C2538u, top);
        amb_ln(xl, y, xr, y, body);
        if (w > 2) {
            int xa = xr - w, xb = xr - w * 55 / 100, xc = xr - w * 22 / 100;
            amb_ln(xa, y, xb, y, amb_mix(body, AMB_COPPER, k * 30 / 255));
            amb_ln(xb, y, xc, y, amb_mix(body, AMB_COPPER, k * 95 / 255));
            amb_ln(xc, y, xr, y, amb_mix(body, amb_mix(AMB_COPPER, AMB_AMBER, k), 80 + k * 175 / 255));
        }
    }
    x0 = AMB_OCX + r + 2;
    y0 = AMB_OCY;
    for (t = 4; t <= 256; t += 4) {
        int c = amb_c(t), s = amb_s(t), l = (c - s) / 2, in;
        x1 = AMB_OCX + (r + 2) * c / 255;
        y1 = AMB_OCY + (r + 2) * s / 255;
        in = 25 + (l > 0 ? l * 2 / 3 : 0);
        amb_ln(x0, y0, x1, y1, amb_mix(AMB_NAVY, AMB_ICE, in));
        x0 = x1;
        y0 = y1;
    }
}

static void amb_orbit(unsigned tick) {
    int y, pass;
    int rot = -9 + amb_s((int)(tick / 4)) * 4 / 255;
    int p1 = (int)(tick * 3u / 2u), p2 = (int)tick, p3 = -(int)(tick / 2u), spin = (int)(tick / 8u);
    for (y = 0; y < AMB_H; y += 8) {
        int d = amb_abs(y + 4 - AMB_OCY);
        box(0, y, AMB_W, 8, amb_mix(0x080C18u, AMB_NAVY, 255 - d * 255 / 150));
    }
    amb_stars(70, 11u, AMB_H, tick, AMB_NAVY);
    for (pass = 0; pass < 2; pass++) {
        amb_ring(200, 56, rot - 5, AMB_ICE, 70, 28, pass, p3, 1, 0);
        amb_ticks(200, 56, rot - 5, pass, spin);
        amb_ring(138, 38, rot + 3, AMB_COPPER, 170, 55, pass, p2, 0, 1);
        amb_ring(80, 22, rot, AMB_ICE, 140, 45, pass, p1, 0, 0);
        amb_sat(200, 56, rot - 5, p3, AMB_ICE, pass, -1, 4);
        amb_sat(138, 38, rot + 3, p2, AMB_AMBER, pass, 1, 5);
        amb_sat(80, 22, rot, p1, AMB_ICE, pass, 1, 5);
        if (pass == 0) {
            int cr = amb_c(rot), sr = amb_s(rot);
            unsigned ac = amb_mix(AMB_NAVY, AMB_ICE, 70);
            amb_planet(tick);
            amb_ln(AMB_OCX + sr * (AMB_PR + 5) / 255, AMB_OCY - cr * (AMB_PR + 5) / 255,
                   AMB_OCX + sr * (AMB_PR + 20) / 255, AMB_OCY - cr * (AMB_PR + 20) / 255, ac);
            amb_ln(AMB_OCX - sr * (AMB_PR + 5) / 255, AMB_OCY + cr * (AMB_PR + 5) / 255,
                   AMB_OCX - sr * (AMB_PR + 16) / 255, AMB_OCY + cr * (AMB_PR + 16) / 255,
                   amb_mix(AMB_NAVY, AMB_ICE, 40));
        }
    }
}

/* ---------------- Relief ---------------- */

static int amb_hf[24][41];

static int amb_lerp(int p0, int p1, int v0, int v1, int l) { return p0 + (p1 - p0) * (l - v0) / (v1 - v0); }

static void amb_cseg(int x0, int y0, int x1, int y1, unsigned col, int in, int heavy, int sweep) {
    int d = amb_abs((x0 + x1) / 2 - sweep);
    unsigned c2;
    if (d < 110)
        in += (110 - d) * (heavy ? 90 : 50) / 110;
    amb_ln(x0, y0, x1, y1, amb_mix(AMB_NAVY, col, in));
    if (heavy) {
        c2 = amb_mix(AMB_NAVY, col, in * 3 / 5);
        if (amb_abs(x1 - x0) >= amb_abs(y1 - y0))
            amb_ln(x0, y0 + 1, x1, y1 + 1, c2);
        else
            amb_ln(x0 + 1, y0, x1 + 1, y1, c2);
    }
}

static void amb_relief(unsigned tick) {
    int i, j, k, y, peaks = 0;
    int ta = (int)(tick / 2u), tb = (int)(tick / 3u), tc = (int)(tick / 5u);
    int sweep = (int)((tick * 3u) % 900u) - 210;

    for (y = 0; y < AMB_H; y += 8)
        box(0, y, AMB_W, 8, amb_mix(AMB_NAVY, 0x0A0F1Bu, y * 255 / AMB_H));

    for (j = 0; j < 24; j++)
        for (i = 0; i < 41; i++) {
            int X = i * 12, Y = j * 12;
            int w = amb_s(Y * 3 / 4 + ta) / 6 + amb_s(X / 2 - tc) / 8;
            int hump = amb_s(X * 128 / 480) * amb_s(Y * 128 / 272) / 255;
            amb_hf[j][i] = amb_s(X * 5 / 6 + w + ta) + amb_s(Y + X / 3 - tb) * 3 / 4 +
                           amb_s((X * 2 - Y * 3) / 2 + tc) / 3 + hump * 3 / 4 - 120;
        }

    for (j = 48; j < AMB_H; j += 96)
        for (i = 48; i < AMB_W; i += 96) {
            unsigned c = amb_mix(AMB_NAVY, AMB_ICE, 38);
            amb_ln(i - 3, j, i + 3, j, c);
            amb_ln(i, j - 3, i, j + 3, c);
        }

    for (j = 0; j < 23; j++)
        for (i = 0; i < 40; i++) {
            int a = amb_hf[j][i], b = amb_hf[j][i + 1], c = amb_hf[j + 1][i + 1], d = amb_hf[j + 1][i];
            int mn = a, mx = a, x0 = i * 12, y0 = j * 12, x1 = x0 + 12, y1 = y0 + 12;
            if (b < mn)
                mn = b;
            if (c < mn)
                mn = c;
            if (d < mn)
                mn = d;
            if (b > mx)
                mx = b;
            if (c > mx)
                mx = c;
            if (d > mx)
                mx = d;
            for (k = 0; k < 19; k++) {
                int l = -576 + k * 64, ex[4], ey[4], e[4], n = 0, f, idx, in, m, p, q;
                unsigned col;
                if (l < mn || l >= mx)
                    continue;
                e[0] = (a > l) != (b > l);
                if (e[0]) {
                    ex[0] = amb_lerp(x0, x1, a, b, l);
                    ey[0] = y0;
                    n++;
                }
                e[1] = (b > l) != (c > l);
                if (e[1]) {
                    ex[1] = x1;
                    ey[1] = amb_lerp(y0, y1, b, c, l);
                    n++;
                }
                e[2] = (d > l) != (c > l);
                if (e[2]) {
                    ex[2] = amb_lerp(x0, x1, d, c, l);
                    ey[2] = y1;
                    n++;
                }
                e[3] = (a > l) != (d > l);
                if (e[3]) {
                    ex[3] = x0;
                    ey[3] = amb_lerp(y0, y1, a, d, l);
                    n++;
                }
                f = k * 255 / 18;
                col = f < 150 ? amb_mix(AMB_JADE, AMB_ICE, f * 255 / 150)
                              : amb_mix(AMB_ICE, AMB_AMBER, (f - 150) * 255 / 105);
                idx = (k % 4) == 1;
                in = idx ? 150 : 48 + f / 5;
                if (n == 2) {
                    p = -1;
                    q = -1;
                    for (m = 0; m < 4; m++)
                        if (e[m]) {
                            if (p < 0)
                                p = m;
                            else
                                q = m;
                        }
                    amb_cseg(ex[p], ey[p], ex[q], ey[q], col, in, idx, sweep);
                } else if (n == 4) {
                    if (((a + b + c + d) / 4 > l) == (a > l)) {
                        amb_cseg(ex[0], ey[0], ex[1], ey[1], col, in, idx, sweep);
                        amb_cseg(ex[2], ey[2], ex[3], ey[3], col, in, idx, sweep);
                    } else {
                        amb_cseg(ex[0], ey[0], ex[3], ey[3], col, in, idx, sweep);
                        amb_cseg(ex[1], ey[1], ex[2], ey[2], col, in, idx, sweep);
                    }
                }
            }
        }

    for (j = 1; j < 23 && peaks < 5; j++)
        for (i = 1; i < 40 && peaks < 5; i++) {
            int v = amb_hf[j][i], di, dj, top = 1;
            if (v <= 400)
                continue;
            for (dj = -1; dj <= 1; dj++)
                for (di = -1; di <= 1; di++)
                    if ((di || dj) && amb_hf[j + dj][i + di] >= v)
                        top = 0;
            if (top) {
                int x = i * 12, yy = j * 12;
                unsigned c = amb_mix(AMB_NAVY, AMB_AMBER, 200);
                amb_ln(x, yy - 4, x + 4, yy + 3, c);
                amb_ln(x + 4, yy + 3, x - 4, yy + 3, c);
                amb_ln(x - 4, yy + 3, x, yy - 4, c);
                peaks++;
            }
        }
}

/* ---------------- Aurora ---------------- */

static void amb_ribbon(int r, unsigned tick) {
    static const int Y0[3] = {92, 128, 178}, A1[3] = {30, 24, 10}, K1[3] = {11, 15, 8}, A2[3] = {14, 12, 6},
                     K2[3] = {27, 23, 19};
    static const int LB[3] = {62, 46, 18}, LV[3] = {36, 26, 8}, IM[3] = {235, 165, 95}, ST[3] = {3, 4, 4},
                     SP[3] = {560, 420, 520};
    static const unsigned HEM[3] = {0x55DDAAu, 0x8CCFE0u, 0xFFB842u};
    static const unsigned TOP[3] = {0x9ED6F0u, 0x2E8F7Au, 0xC2703Au};
    const unsigned sky = 0x0A0F1Du;
    int t = (int)tick, x, px = 0, py = 0, have = 0;
    int xs = (r == 1 ? 80 : -60) + amb_s(t / 7 + r * 85) * (r == 1 ? 90 : 40) / 255;
    unsigned mid = amb_mix(HEM[r], TOP[r], 128);
    unsigned edge = amb_mix(HEM[r], 0xFFFFFFu, r == 0 ? 60 : 20);
    for (x = -6 + r; x <= 486; x += ST[r]) {
        int u = (x - xs) * 128 / SP[r], env, yc, fold, in, len, dx, x1, y1, x2, y2, x3, y3, hi;
        if (u <= 0 || u >= 128) {
            have = 0;
            continue;
        }
        env = amb_s(u);
        yc = Y0[r] + (amb_s(x * K1[r] / 16 + t * (r + 2) / 3 + r * 70) * A1[r] +
                      amb_s(x * K2[r] / 16 - t * (3 - r) / 2) * A2[r]) /
                         255;
        fold = amb_s(x * (23 + r * 6) / 16 + t * 2 + yc * 3);
        in = IM[r] * (140 + fold * 115 / 255) / 255 * env / 255;
        if (in >= 6) {
            len = LB[r] + amb_s(x * (9 + r * 4) / 16 - t * 3 / 2 + r * 40) * LV[r] / 255;
            dx = amb_s(x * 3 / 16 + t / 2 + r * 60) * 7 / 255;
            x1 = x + dx * 25 / 100;
            y1 = yc - len * 25 / 100;
            x2 = x + dx * 55 / 100;
            y2 = yc - len * 55 / 100;
            x3 = x + dx;
            y3 = yc - len;
            amb_ln(x, yc, x1, y1, amb_mix(sky, HEM[r], in));
            amb_ln(x1, y1, x2, y2, amb_mix(sky, mid, in * 55 / 100));
            amb_ln(x2, y2, x3, y3, amb_mix(sky, TOP[r], in * 25 / 100));
        }
        if (have) {
            hi = in * 5 / 4 + 20;
            amb_ln(px, py, x, yc, amb_mix(sky, edge, hi));
            if (r == 0)
                amb_ln(px, py + 1, x, yc + 1, amb_mix(sky, HEM[r], in * 2 / 3));
        }
        px = x;
        py = yc;
        have = 1;
    }
}

static void amb_aurora(unsigned tick) {
    int y, x, r, px = 0, py = 0;
    const unsigned land = 0x04060Cu;
    for (y = 0; y < AMB_H; y += 8) {
        int g = y * 255 / 232;
        unsigned c = amb_mix(0x04070Fu, AMB_NAVY, g);
        if (y > 140) {
            int j = (y - 140) * 20 / 96;
            if (j > 20)
                j = 20;
            c = amb_mix(c, AMB_JADE, j);
        }
        box(0, y, AMB_W, 8, c);
    }
    amb_stars(100, 77u, 228, tick, 0x080C17u);
    for (r = 2; r >= 0; r--)
        amb_ribbon(r, tick);
    for (x = 0; x < AMB_W; x += 4) {
        int yh =
            236 + (amb_s(x * 3 / 8 + 40) * 9 + amb_s(x * 9 / 8 + 10) * 3 + amb_s(x / 5 + 100) * 12) / 255;
        box(x, yh, 4, AMB_H - yh, land);
        if (x)
            amb_ln(px, py, x, yh, amb_mix(land, AMB_JADE, 45 + amb_s(x * 11 / 16 + (int)tick) * 12 / 255));
        px = x;
        py = yh;
    }
}

/* Lichtlinie: one thread of light drifting across the dark, a dim echo trailing behind it.
   Speeds are chosen so the shape never repeats within minutes and no pixel jumps more than ~1 px per frame. */
static int lumen_y(int x, uint32_t ms, int h) {
    int t = (int)(ms / 23);
    int v = sin8((unsigned)(x * 3 / 4 + t / 7)) * 5 + sin8((unsigned)(x * 7 / 5 - t / 5 + 90)) * 3 +
            sin8((unsigned)(x / 3 + t / 13 + 170)) * 4;
    return h / 2 + v * (h * 3 / 10) / (12 * 255);
}
static void lumen(int x0, int y0, int w, int h, uint32_t ms, unsigned core, unsigned glow, int spread) {
    /* the light brightens toward a slowly travelling crest */
    int crest = (int)(ms / 40 % (unsigned)(w + w / 2)) - w / 4;
    int prev = lumen_y(0, ms, h);
    for (int i = 0; i < w; i++) {
        int x = i * 480 / (w > 0 ? w : 1);
        int y = lumen_y(x, ms, h), e = lumen_y(x, ms - 2600, h);
        int d = i - crest;
        if (d < 0)
            d = -d;
        int lift = d < w / 3 ? 255 - d * 255 / (w / 3) : 0;
        unsigned a = (unsigned)(150 + lift * 105 / 255);
        for (int k = -spread; k <= spread; k++) {
            int yy = y0 + y + k;
            if (yy < y0 || yy >= y0 + h)
                continue;
            int falloff = spread - (k < 0 ? -k : k) + 1;
            blend(x0 + i, yy, glow, a * (unsigned)(falloff * falloff) / (unsigned)((spread + 1) * (spread + 1) * 2));
        }
        if (e >= 0 && e < h)
            blend(x0 + i, y0 + e, glow, a / 6);
        /* close the gap to the previous column so steep flanks stay one continuous thread */
        int lo = prev < y ? prev : y, hi = prev < y ? y : prev;
        if (hi - lo > 1)
            lo++;
        for (int yy = lo; yy <= hi; yy++)
            if (yy >= 0 && yy < h)
                blend(x0 + i, y0 + yy, core, yy == y ? a : a * 3 / 4);
        if (y + 1 < h)
            blend(x0 + i, y0 + y + 1, core, a / 3);
        prev = y;
    }
}
static void ambient_line_mini(int x, int y, int w, int h, uint32_t ms) {
    box(x, y, w, h, 0x070A13u);
    lumen(x, y, w, h, ms, 0xFFE2A8u, 0xFFB842u, 3);
}
static void ambient_line(uint32_t ms) { lumen(0, 0, W, H, ms, 0xFFE9C2u, 0xFFB842u, 7); }

static void ambient_scene(int scene, unsigned tick) {
    int s = scene % 3;
    if (s < 0)
        s += 3;
    amb_nseg = 0;
    if (s == 0)
        amb_orbit(tick);
    else if (s == 1)
        amb_relief(tick);
    else
        amb_aurora(tick);
}
