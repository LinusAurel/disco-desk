/* Ambient scenes in the "Nachtglas" language: deep indigo night, light on dark glass.

   Every scene paints the full 480x272 frame. Soft, large areas go through a row composer: per row a
   coarse background (gradient plus wide glows, one knot every 8 px) and an 8.8 fixed-point accumulator
   for per-pixel light are combined and written with a 4x4 ordered dither, so dark gradients do not band.
   Thin light (lines, trails, dots) is added afterwards with anti-aliased, additive primitives. The
   top-left corner, where the clock sits, is dimmed by a smooth mask.

   Everything that runs per frame is integer math: the firmware is built without a hardware float ABI,
   so float only appears in one-time table setup and in compile-time constants (AMB_F, AMB_P).
   Units: positions in Q8 pixels, angles and phases in Q16 turns, sine in Q15. No libm, no malloc.

   API: AMB_SCENES, amb_name(scene), ambient_scene(scene, ms), ambient_scene_mini(scene, x, y, w, h, ms). */

#define AMB_SCENES 10

/* The firmware is built with -Os; these loops want the speed of -O2. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("O2")
#endif
#define AMB_F(f) ((int)((f) * 65536.0 + ((f) < 0 ? -0.5 : 0.5))) /* turns or fractions, Q16 */
#define AMB_P(f) ((int)((f) * 256.0 + 0.5))                      /* pixels, Q8 */

enum { AMB_GLOWS = 6, AMB_COLS = 6 };

static const unsigned AMB_HAZE = 0x2A1B4Au, AMB_VIOLET = 0x6E3CAAu, AMB_DEEP = 0x0F2A44u, AMB_CORAL = 0xFF9A76u,
                      AMB_AMBER = 0xFFC46Bu, AMB_EMBER = 0xFF7A55u, AMB_CYAN = 0x7FE0FFu, AMB_MINT = 0x8CF0C4u,
                      AMB_PEACH = 0xFFC9A8u, AMB_LAVENDER = 0xB4A4FFu, AMB_STAR = 0xE4E0FFu;

/* ---- tables and state ---------------------------------------------------------------------------- */

static short amb_st[1025];                        /* sin over one turn, Q15 */
static unsigned short amb_g2[1024];               /* 65535 * exp(-i/64): gaussian indexed by t^2 * 64 */
static unsigned short amb_kern[64], amb_halo[64]; /* line core and halo over distance in 1/16 px */
static unsigned char amb_gain[65];                /* 128 * sqrt(1 + s^2) for |slope| s = i/64 */
static unsigned char amb_zx[480], amb_zy[272];    /* clock zone weights, 255 inside */
static int amb_acc[480 * 3];                      /* one row, r g b in 8.8 */
static int amb_base[3];                           /* row base colour in 8.8 */
static int amb_kn[61][3], amb_kflat;              /* row background at every 8th pixel (base + wide glows) */
static int amb_lo = 480, amb_hi;                  /* touched x range of the current row */
static int amb_col[AMB_COLS][480];                /* per-column scratch shared by all scenes */
static struct {
    int lo, hi, wide;
    unsigned short gx[480], gy[272];
} amb_gl[AMB_GLOWS];
static int amb_calm_bg = 96, amb_calm_fg = 150, amb_zone = 1;
static int amb_cx0, amb_cy0, amb_cx1 = 480, amb_cy1 = 272; /* clip for additive primitives */
static const short *amb_floor;                             /* optional per-column y limit (exclusive) */
static int amb_ready;

/* one-time table setup only */
static float amb_fexp(float x) { /* x <= 0 */
    float y = 1.0f + x / 1024.0f;
    if (y <= 0.0f)
        return 0.0f;
    for (int i = 0; i < 10; i++)
        y *= y;
    return y;
}
static int amb_isqrt(unsigned v) {
    unsigned r = 0, b = 1u << 30;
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
    return (int)r;
}
static int amb_smooth(int v, int a, int b) { /* 0..255 smoothstep of v between a and b */
    if (v <= a)
        return 0;
    if (v >= b)
        return 255;
    int t = (v - a) * 255 / (b - a);
    return t * t * (765 - 2 * t) / 65025;
}

static void amb_init(void) {
    double s = 0, c = 1, cs = 0.99998117528260111, sn = 0.0061358846491544753; /* cos, sin of 1/1024 turn */
    for (int i = 0; i <= 1024; i++) {
        amb_st[i] = (short)(s * 32767.0 + (s < 0 ? -0.5 : 0.5));
        double ns = s * cs + c * sn, nc = c * cs - s * sn;
        s = ns;
        c = nc;
    }
    for (int i = 0; i < 1024; i++)
        amb_g2[i] = (unsigned short)(65535.0f * amb_fexp(-(float)i / 64.0f));
    for (int i = 0; i < 64; i++) {
        amb_kern[i] = (unsigned short)(i < 16 ? (16 - i) * 4096 - (i ? 0 : 1) : 0);
        float d = (float)i / 16.0f;
        amb_halo[i] = (unsigned short)(65535.0f * amb_fexp(-d * d / 1.1f) * (1.0f - (float)i / 64.0f));
    }
    for (int i = 0; i <= 64; i++)
        amb_gain[i] = (unsigned char)amb_isqrt((unsigned)(16384 + 4 * i * i));
    for (int x = 0; x < 480; x++)
        amb_zx[x] = (unsigned char)(255 - amb_smooth(x, 190, 340));
    for (int y = 0; y < 272; y++)
        amb_zy[y] = (unsigned char)(255 - amb_smooth(y, 80, 170));
    amb_ready = 1;
}

/* Q16 turns -> Q15 */
static inline int amb_sin(int ph) {
    unsigned p = (unsigned)ph;
    int i = (int)(p >> 6 & 1023u), f = (int)(p & 63u);
    return amb_st[i] + ((amb_st[i + 1] - amb_st[i]) * f >> 6);
}
static inline int amb_cos(int ph) { return amb_sin(ph + 16384); }
/* phase (Q16 turns) of an oscillator with the given period; exact over the whole uint32 ms range */
static int amb_ph(uint32_t ms, uint32_t period) { return (int)(((uint64_t)(ms % period) << 16) / period); }
static inline int amb_m15(int a, int s) { return (int)(((long long)a * s) >> 15); } /* a * sin */
static inline int amb_gauss(int t) {                                                 /* exp(-t^2), t in Q8 -> Q16 */
    unsigned i = (unsigned)((long long)t * t >> 10);
    return i < 1024u ? amb_g2[i] : 0;
}

static unsigned amb_hash(unsigned n) {
    n ^= n >> 16;
    n *= 0x7FEB352Du;
    n ^= n >> 15;
    n *= 0x846CA68Bu;
    n ^= n >> 16;
    return n;
}
static int amb_rnd(unsigned i, unsigned k) { /* 0..65535 */
    return (int)(amb_hash(i * 0x9E3779B9u ^ (k * 0x85EBCA6Bu + 0x2545F491u)) >> 16);
}
static unsigned amb_mix(unsigned a, unsigned b, int t) { /* t 0..256 */
    if (t <= 0)
        return a;
    if (t >= 256)
        return b;
    int ra = (int)(a >> 16 & 255u), ga = (int)(a >> 8 & 255u), ba = (int)(a & 255u);
    ra += ((int)(b >> 16 & 255u) - ra) * t >> 8;
    ga += ((int)(b >> 8 & 255u) - ga) * t >> 8;
    ba += ((int)(b & 255u) - ba) * t >> 8;
    return (unsigned)ra << 16 | (unsigned)ga << 8 | (unsigned)ba;
}
/* colour ramp through n stops, u in Q16 */
static unsigned amb_ramp(const unsigned *c, int n, int u) {
    if (u <= 0)
        return c[0];
    if (u >= 65536)
        return c[n - 1];
    int p = u * (n - 1), i = p >> 16;
    return amb_mix(c[i], c[i + 1], (p & 0xFFFF) >> 8);
}

/* ---- row composer -------------------------------------------------------------------------------- */

static inline void amb_touch(int lo, int hi) {
    if (lo < 0)
        lo = 0;
    if (hi > 480)
        hi = 480;
    if (lo < amb_lo)
        amb_lo = lo;
    if (hi > amb_hi)
        amb_hi = hi;
}
static void amb_base_knots(void) {
    for (int k = 0; k <= 60; k++) {
        amb_kn[k][0] = amb_base[0];
        amb_kn[k][1] = amb_base[1];
        amb_kn[k][2] = amb_base[2];
    }
    amb_kflat = 1;
}
static void amb_set_base(unsigned c) {
    amb_base[0] = (int)(c >> 16 & 255u) << 8;
    amb_base[1] = (int)(c >> 8 & 255u) << 8;
    amb_base[2] = (int)(c & 255u) << 8;
    amb_base_knots();
}
/* vertical gradient: stops as y,colour pairs, y ascending */
typedef struct {
    short y;
    unsigned c;
} AmbStop;
static void amb_grad(const AmbStop *s, int n, int y) {
    int i = 1;
    if (y <= s[0].y) {
        amb_set_base(s[0].c);
        return;
    }
    while (i < n && y > s[i].y)
        i++;
    if (i == n) {
        amb_set_base(s[n - 1].c);
        return;
    }
    int t = (y - s[i - 1].y) * 65536 / (s[i].y - s[i - 1].y);
    unsigned a = s[i - 1].c, b = s[i].c;
    for (int k = 0; k < 3; k++) {
        int sh = 16 - 8 * k, ca = (int)(a >> sh & 255u) << 8, cb = (int)(b >> sh & 255u) << 8;
        amb_base[k] = ca + (int)(((long long)(cb - ca) * t) >> 16);
    }
    amb_base_knots();
}
/* add colour c with 16-bit weight w (65536 = full) */
static inline void amb_addw(int x, unsigned c, int w) {
    int *a = amb_acc + x * 3;
    a[0] += (int)(c >> 16 & 255u) * w >> 8;
    a[1] += (int)(c >> 8 & 255u) * w >> 8;
    a[2] += (int)(c & 255u) * w >> 8;
}
/* row background at x, as the flush interpolates it */
static inline void amb_bg3(int x, int *o) {
    int k = x >> 3, f = x & 7;
    for (int ch = 0; ch < 3; ch++)
        o[ch] = (amb_kn[k][ch] * 8 + (amb_kn[k + 1][ch] - amb_kn[k][ch]) * f) >> 3;
}
/* replace the background with colour c at coverage w (65536 = opaque) */
static inline void amb_setw(int x, unsigned c, int w) {
    int *a = amb_acc + x * 3, b[3];
    amb_bg3(x, b);
    a[0] += (((int)(c >> 16 & 255u) << 8) - b[0] - a[0]) * (w >> 4) >> 12;
    a[1] += (((int)(c >> 8 & 255u) << 8) - b[1] - a[1]) * (w >> 4) >> 12;
    a[2] += (((int)(c & 255u) << 8) - b[2] - a[2]) * (w >> 4) >> 12;
}
static inline uint32_t amb_px8(int r, int g, int b) { /* 8.8 channels, dither already added */
    if ((unsigned)(r | g | b) > 65535u) {
        r = r < 0 ? 0 : r > 65535 ? 65535 : r;
        g = g < 0 ? 0 : g > 65535 ? 65535 : g;
        b = b < 0 ? 0 : b > 65535 ? 65535 : b;
    }
    return 0xff000000u | (uint32_t)(r & 0xff00) << 8 | (uint32_t)(g & 0xff00) | (uint32_t)b >> 8;
}
/* Write row y: background knots + accumulator, clock-zone dimming, 4x4 ordered dither; clears the
   accumulator. A row with a flat background and no touched pixels costs one store per pixel; untouched
   blocks of 8 px with a nearly flat background cost about one store per pixel too. The clock-zone mask
   is smooth, so it is applied to the knots and, for touched blocks, once per block. */
static void amb_flush(int y) {
    static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const unsigned char *bd = bay[y & 3];
    uint32_t *row = surface + (H - 1 - y) * W + W - 1;
    int lo = amb_lo, hi = amb_hi, d0 = bd[0] * 16 + 8, d1 = bd[1] * 16 + 8, d2 = bd[2] * 16 + 8, d3 = bd[3] * 16 + 8;
    int wy = amb_zone ? amb_zy[y] * amb_calm_bg : 0, kz[61][3], mb[42];
    int(*kn)[3] = amb_kn;
    if (amb_kflat && !wy && lo >= hi) {
        int r = amb_base[0], g = amb_base[1], b = amb_base[2];
        uint32_t q0 = amb_px8(r + d0, g + d0, b + d0), q1 = amb_px8(r + d1, g + d1, b + d1),
                 q2 = amb_px8(r + d2, g + d2, b + d2), q3 = amb_px8(r + d3, g + d3, b + d3);
        for (int x = 0; x < W; x += 4) {
            row[-x] = q0;
            row[-x - 1] = q1;
            row[-x - 2] = q2;
            row[-x - 3] = q3;
        }
        return;
    }
    if (wy) { /* the zone ends at x = 340: knots 0..42, blocks 0..41 */
        for (int k = 0; k <= 60; k++) {
            int m = k <= 42 ? 256 - (amb_zx[k * 8] * wy >> 16) : 256;
            kz[k][0] = amb_kn[k][0] * m >> 8;
            kz[k][1] = amb_kn[k][1] * m >> 8;
            kz[k][2] = amb_kn[k][2] * m >> 8;
        }
        for (int k = 0; k < 42; k++)
            mb[k] = 256 - (amb_zx[k * 8 + 4] * wy >> 16);
        kn = kz;
    }
#define AMB_PX(j, d)                                                                                           \
    p[-(j)] = amb_px8((r >> 3) + a[3 * (j)] + (d), (g >> 3) + a[3 * (j) + 1] + (d), (b >> 3) + a[3 * (j) + 2] + (d)); \
    r += dr;                                                                                                   \
    g += dg;                                                                                                   \
    b += db;
#define AMB_PM(j, d)                                                                                           \
    p[-(j)] = amb_px8((r >> 3) + (a[3 * (j)] * m >> 8) + (d), (g >> 3) + (a[3 * (j) + 1] * m >> 8) + (d),     \
                      (b >> 3) + (a[3 * (j) + 2] * m >> 8) + (d));                                             \
    r += dr;                                                                                                   \
    g += dg;                                                                                                   \
    b += db;
#define AMB_PB(j, d)                                                                                           \
    p[-(j)] = amb_px8((r >> 3) + (d), (g >> 3) + (d), (b >> 3) + (d));                                         \
    r += dr;                                                                                                   \
    g += dg;                                                                                                   \
    b += db;
    for (int k = 0; k < 60; k++) {
        int x0 = k * 8;
        int r = kn[k][0] * 8, g = kn[k][1] * 8, b = kn[k][2] * 8, dr = kn[k + 1][0] - kn[k][0],
            dg = kn[k + 1][1] - kn[k][1], db = kn[k + 1][2] - kn[k][2];
        uint32_t *p = row - x0;
        const int *a = amb_acc + x0 * 3;
        if (x0 + 8 > lo && x0 < hi) {
            if (wy && k < 42) {
                int m = mb[k];
                AMB_PM(0, d0) AMB_PM(1, d1) AMB_PM(2, d2) AMB_PM(3, d3) AMB_PM(4, d0) AMB_PM(5, d1) AMB_PM(6, d2)
                AMB_PM(7, d3)
            } else {
                AMB_PX(0, d0) AMB_PX(1, d1) AMB_PX(2, d2) AMB_PX(3, d3) AMB_PX(4, d0) AMB_PX(5, d1) AMB_PX(6, d2)
                AMB_PX(7, d3)
            }
        } else if ((unsigned)(dr + 31) <= 62u && (unsigned)(dg + 31) <= 62u && (unsigned)(db + 31) <= 62u) {
            /* nearly flat (under 1/8 level across the block): one colour, four dither phases */
            r = (r >> 3) + (dr >> 1), g = (g >> 3) + (dg >> 1), b = (b >> 3) + (db >> 1);
            uint32_t q0 = amb_px8(r + d0, g + d0, b + d0), q1 = amb_px8(r + d1, g + d1, b + d1),
                     q2 = amb_px8(r + d2, g + d2, b + d2), q3 = amb_px8(r + d3, g + d3, b + d3);
            p[0] = q0, p[-1] = q1, p[-2] = q2, p[-3] = q3, p[-4] = q0, p[-5] = q1, p[-6] = q2, p[-7] = q3;
        } else {
            AMB_PB(0, d0) AMB_PB(1, d1) AMB_PB(2, d2) AMB_PB(3, d3) AMB_PB(4, d0) AMB_PB(5, d1) AMB_PB(6, d2)
            AMB_PB(7, d3)
        }
    }
#undef AMB_PX
#undef AMB_PM
#undef AMB_PB
    if (hi > lo)
        __builtin_memset(amb_acc + lo * 3, 0, (unsigned)(hi - lo) * 3 * sizeof(int));
    amb_lo = 480;
    amb_hi = 0;
}

/* separable gaussian glow: prepare once per frame, then add per row. Wide glows (sx >= 24) live on the
   8 px background knots and cost almost nothing per pixel. */
static void amb_glow(int i, int cx, int cy, int sx, int sy) {
    int x, y, rx = 65536 / sx, ry = 65536 / sy;
    amb_gl[i].lo = 480;
    amb_gl[i].hi = 0;
    amb_gl[i].wide = sx >= 24;
    for (x = 0; x < 480; x++) {
        unsigned t = (unsigned)((x - cx) * (x - cx)) * 64u;
        int idx = (int)((unsigned long long)t * (unsigned)rx * (unsigned)rx >> 32);
        amb_gl[i].gx[x] = idx < 1024 ? amb_g2[idx] : 0;
        if (amb_gl[i].gx[x] > 40) {
            if (x < amb_gl[i].lo)
                amb_gl[i].lo = x;
            amb_gl[i].hi = x + 1;
        }
    }
    for (y = 0; y < 272; y++) {
        unsigned t = (unsigned)((y - cy) * (y - cy)) * 64u;
        int idx = (int)((unsigned long long)t * (unsigned)ry * (unsigned)ry >> 32);
        amb_gl[i].gy[y] = idx < 1024 ? amb_g2[idx] : 0;
    }
}
static void amb_glow_row(int i, int y, unsigned c, int a, int off) { /* a 0..256, off: x shift */
    if (y < 0 || y >= 272)
        return;
    int wy = amb_gl[i].gy[y] * a >> 8, lo = amb_gl[i].lo + off, hi = amb_gl[i].hi + off;
    if (wy < 16)
        return;
    int cr = (int)(c >> 16 & 255u), cg = (int)(c >> 8 & 255u), cb = (int)(c & 255u);
    if (amb_gl[i].wide) {
        for (int k = 0; k <= 60; k++) {
            int x = k * 8 - off;
            x = x < 0 ? 0 : x > 479 ? 479 : x;
            int w = (int)((long long)amb_gl[i].gx[x] * wy >> 16);
            if (w) {
                amb_kn[k][0] += cr * w >> 8;
                amb_kn[k][1] += cg * w >> 8;
                amb_kn[k][2] += cb * w >> 8;
            }
        }
        amb_kflat = 0;
        return;
    }
    if (lo < 0)
        lo = 0;
    if (hi > 480)
        hi = 480;
    amb_touch(lo, hi);
    for (int x = lo; x < hi; x++)
        amb_addw(x, c, amb_gl[i].gx[x - off] * wy >> 16);
}

/* ---- additive anti-aliased primitives on the finished frame -------------------------------------- */

static inline void amb_plus(int x, int y, unsigned c, int a) { /* a 0..256 (more saturates) */
    if (x < amb_cx0 || y < amb_cy0 || x >= amb_cx1 || y >= amb_cy1 || a <= 0)
        return;
    if (amb_floor && y >= amb_floor[x])
        return;
    if (amb_zone) {
        int w = amb_zx[x] * amb_zy[y];
        if (w)
            a = a * (65536 - (w * amb_calm_fg >> 8)) >> 16;
    }
    uint32_t *p = surface + (H - 1 - y) * W + W - 1 - x, o = *p;
    int r = (int)(o >> 16 & 255u) + ((int)(c >> 16 & 255u) * a >> 8);
    int g = (int)(o >> 8 & 255u) + ((int)(c >> 8 & 255u) * a >> 8);
    int b = (int)(o & 255u) + ((int)(c & 255u) * a >> 8);
    *p = 0xff000000u | (uint32_t)(r > 255 ? 255 : r) << 16 | (uint32_t)(g > 255 ? 255 : g) << 8 |
         (uint32_t)(b > 255 ? 255 : b);
}

/* Wu-style segment with optional halo. Coordinates in Q8 pixels (pixel centres on integers), half-open
   at the far end so polylines do not double-light their joints. a0/a1: alpha at the ends; glow 0..256. */
static void amb_seg(int x0, int y0, int x1, int y1, unsigned c, int a0, int a1, int glow) {
    int dx = x1 - x0, dy = y1 - y0, steep = (dy < 0 ? -dy : dy) > (dx < 0 ? -dx : dx);
    int u0 = steep ? y0 : x0, u1 = steep ? y1 : x1, v0 = steep ? x0 : y0, v1 = steep ? x1 : y1, t;
    if (u1 < u0) {
        t = u0, u0 = u1, u1 = t;
        t = v0, v0 = v1, v1 = t;
        t = a0, a0 = a1, a1 = t;
    }
    int du = u1 - u0;
    if (du < 4)
        return;
    int slope = (int)(((long long)(v1 - v0) << 16) / du), as = slope < 0 ? -slope : slope; /* Q16 */
    int gain = amb_gain[as >> 10 > 64 ? 64 : as >> 10];
    int lo = (u0 + 255) >> 8, hi = (u1 + 255) >> 8, n = hi - lo;
    int lim0 = (steep ? amb_cy0 : amb_cx0) - 2, lim1 = (steep ? amb_cy1 : amb_cx1) + 2;
    if (n <= 0)
        return;
    int aq = a0 * gain, da = (a1 - a0) * gain / n;
    if (lo < lim0) {
        aq += da * (lim0 - lo);
        lo = lim0;
    }
    if (hi > lim1)
        hi = lim1;
    int vq = v0 * 256 + (int)((long long)slope * (lo * 256 - u0) >> 8), R = glow ? 2 : 0;
    for (int i = lo; i < hi; i++, vq += slope, aq += da) {
        int a = aq >> 7, vi = vq >> 16, f = (vq >> 12) & 15;
        for (int k = -R; k <= R + 1; k++) {
            int d = (k << 4) - f;
            d = d < 0 ? -d : d;
            if (d >= 64)
                continue;
            int w = amb_kern[d] + (glow * amb_halo[d] >> 8), al = a * w >> 16;
            if (steep)
                amb_plus(vi + k, i, c, al);
            else
                amb_plus(i, vi + k, c, al);
        }
    }
}

/* soft gaussian dot at a Q8 position, r in Q8 (sigma = r / sqrt 2); a is the peak alpha */
static void amb_dot(int x, int y, int r, unsigned c, int a) {
    if (a <= 0 || r < 32)
        return;
    int ext = (r * 3 >> 8) + 1, cx = x >> 8, cy = y >> 8, r2 = r * r >> 8, rcp = (64 << 16) / r2;
    for (int j = cy - ext; j <= cy + ext + 1; j++) {
        int dy = j * 256 - y, dy2 = dy * dy >> 8;
        if (dy2 >= r2 * 16)
            continue;
        for (int i = cx - ext; i <= cx + ext + 1; i++) {
            int dx = i * 256 - x, d2 = (dx * dx >> 8) + dy2;
            if (d2 >= r2 * 16)
                continue;
            int idx = (int)((unsigned)d2 * (unsigned)rcp >> 16);
            if (idx < 1024)
                amb_plus(i, j, c, a * amb_g2[idx] >> 16);
        }
    }
}

/* faint twinkling stars; ymax excludes the ground */
static void amb_stars(int n, unsigned seed, int ymax, uint32_t ms, int bright) {
    for (int i = 0; i < n; i++) {
        unsigned s = seed + (unsigned)i;
        int x = amb_rnd(s, 1) * 480 >> 8, y = amb_rnd(s, 2) * ymax >> 8, m = amb_rnd(s, 3);
        int tw = amb_sin(amb_ph(ms, 5000u + (uint32_t)(m * 9000 >> 16)) + m * 7);
        int a = bright * (16384 + (3 * ((m >> 1) * (m >> 1) >> 14) >> 2)) >> 16;
        a = a * (24576 + (tw >> 2)) >> 15;
        unsigned c = m > 55705 ? AMB_PEACH : m > 39321 ? 0xC8E8FFu : AMB_STAR;
        amb_dot(x, y, m > 58982 ? 243 : 179, c, a);
    }
}

static void amb_begin(int calm_bg, int calm_fg) {
    if (!amb_ready)
        amb_init();
    amb_calm_bg = calm_bg;
    amb_calm_fg = calm_fg;
    amb_zone = 1;
    amb_cx0 = 0;
    amb_cy0 = 0;
    amb_cx1 = 480;
    amb_cy1 = 272;
    amb_floor = 0;
    amb_lo = 480;
    amb_hi = 0;
}

/* ===================================================================================================
   0 Orbit: a dark planet lit from the right, three tilted rings, satellites with fading wakes */

static void amb_orbit(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x09081Au}, {150, 0x0B0A22u}, {271, 0x0B1026u}};
    static const unsigned litc[] = {0x100D28u, 0x1A1540u, 0x33276Au, 0x7A4E8Eu, 0xE08A80u, 0xFFB880u};
    static unsigned lit[129];
    static unsigned char nzt[257], rimt[257];
    static int ready;
    enum { CX = 318, CY = 150, PR = 38 };
    if (!ready) {
        for (int i = 0; i <= 128; i++) {
            float l = (float)i / 64.0f - 1.0f, u = (l + 0.22f) * 0.9f;
            u = u < 0.0f ? 0.0f : u * u * (1.6f - 0.6f * u);
            lit[i] = amb_ramp(litc, 6, (int)(u * 65536.0f));
        }
        for (int i = 0; i <= 256; i++) {
            int nz = amb_isqrt((unsigned)((256 - i) * 256));
            nzt[i] = (unsigned char)(nz > 255 ? 255 : nz);
            int o = 256 - nz;
            rimt[i] = (unsigned char)(o * o / 256 * o / 256 > 255 ? 255 : o * o / 256 * o / 256);
        }
        ready = 1;
    }
    int la = AMB_F(0.03) * amb_sin(amb_ph(ms, 600000u)) >> 15;
    int lx = 200 * amb_cos(la) >> 15, ly = -77, lz = 141 + (51 * amb_sin(la) >> 15);
    int ln = amb_isqrt((unsigned)(lx * lx + ly * ly + lz * lz));
    lx = lx * 256 / ln;
    ly = ly * 256 / ln;
    lz = lz * 256 / ln;
    const int rpr = 65536 / PR, rcp2 = 256 * 65536 / (PR * PR);
    amb_glow(0, CX, CY, 220, 120);
    amb_glow(1, 40, 272, 240, 110);
    amb_glow(2, CX + 30, CY - 10, 70, 60);
    for (int y = 0; y < 272; y++) {
        amb_grad(sky, 3, y);
        amb_glow_row(0, y, AMB_HAZE, 150, 0);
        amb_glow_row(1, y, AMB_DEEP, 170, 0);
        amb_glow_row(2, y, 0x3A2560u, 70, 0);
        int dy = y - CY;
        if (dy > -PR - 9 && dy < PR + 9) {
            int nyq = dy * 65536 / PR;
            int band = (15 * amb_sin((int)((long long)nyq * AMB_F(2.6) >> 16) + AMB_F(0.1)) +
                        8 * amb_sin((int)((long long)nyq * AMB_F(6.3) >> 16))) >> 15;
            int bandf = 20 + band * 4 / 5;
            amb_touch(CX - PR - 9, CX + PR + 10);
            for (int x = CX - PR - 9; x <= CX + PR + 9; x++) {
                int dx = x - CX, d2 = dx * dx + dy * dy;
                int sdot = (dx * lx + dy * ly) * rpr >> 16;
                if (d2 < (PR + 1) * (PR + 1)) {
                    int q = d2 * rcp2 >> 16, nz = nzt[q > 256 ? 256 : q];
                    int l = sdot + (nz * lz >> 8), li = (l + 256) >> 2;
                    unsigned col = lit[li < 0 ? 0 : li > 128 ? 128 : li];
                    col = amb_mix(col, 0x0E0B24u, bandf);
                    int rim = rimt[q > 256 ? 256 : q] * (sdot > 0 ? 64 + sdot : 31) >> 8;
                    col = amb_mix(col, 0x9FD8FFu, rim * 141 >> 8);
                    int cov = 32768 + (PR * PR - d2) * (32768 / PR);
                    if (cov > 0)
                        amb_setw(x, col, cov > 65536 ? 65536 : cov);
                }
                if (d2 > (PR - 1) * (PR - 1) && d2 < (PR + 9) * (PR + 9)) {
                    int dd = (d2 - PR * PR) * 128 / PR; /* distance outside the limb, Q8 */
                    int w = amb_gauss(dd * 5 / 16) * 14000 >> 16;
                    amb_addw(x, 0x7F8CFFu, w * (sdot > 0 ? 128 + sdot : 90) >> 8);
                }
            }
        }
        amb_flush(y);
    }
    amb_stars(70, 11u, 272, ms, 120);

    int rot = AMB_F(-0.022) + (AMB_F(0.008) * amb_sin(amb_ph(ms, 420000u)) >> 15);
    static const int RA[3] = {82, 136, 196}, RB[3] = {22, 37, 54}, AB[3] = {40, 38, 26}, AF[3] = {110, 120, 70};
    static const unsigned RC[3] = {0x7FE0FFu, 0xFFB07Au, 0xA898F0u};
    static const uint32_t RP[3] = {47000u, 83000u, 151000u};
    const int NS = 144, lo2 = (PR * 2 + 1) * (PR * 2 + 1) * 64, hi2 = (PR * 2 + 5) * (PR * 2 + 5) * 64;
    for (int r = 2; r >= 0; r--) {
        int tilt = rot + (r == 1 ? AMB_F(0.006) : r == 2 ? AMB_F(-0.009) : 0), cr = amb_cos(tilt), sr = amb_sin(tilt);
        int sat = r == 2 ? 65536 - amb_ph(ms, RP[r]) : amb_ph(ms, RP[r]);
        int px = 0, py = 0;
        for (int i = 0; i <= NS; i++) {
            int th = i * 65536 / NS, ex = RA[r] * amb_cos(th) >> 7, ey = RB[r] * amb_sin(th) >> 7;
            int x = CX * 256 + amb_m15(ex, cr) - amb_m15(ey, sr), y = CY * 256 + amb_m15(ex, sr) + amb_m15(ey, cr);
            if (i) {
                int mid = th - 32768 / NS, front = amb_sin(mid), cov = 256;
                if (front < 0) {
                    int mx = ((x + px) >> 5) - CX * 16, my = ((y + py) >> 5) - CY * 16, md2 = mx * mx + my * my;
                    cov = md2 <= lo2 ? 0 : md2 >= hi2 ? 256 : (md2 - lo2) * 256 / (hi2 - lo2);
                }
                int behind = (r == 2 ? mid - sat : sat - mid) & 0xFFFF;
                int wake = behind < 10486 ? (10486 - behind) * 256 / 10486 : 0;
                wake = wake * wake >> 8;
                int sh = front > 0 ? AF[r] * (22938 + (front * 3 / 10)) >> 15 : AB[r];
                int a = (sh + (wake * 190 >> 8)) * cov >> 8;
                if (a > 0)
                    amb_seg(px, py, x, y, amb_mix(RC[r], AMB_PEACH, wake >> 1), a, a,
                            wake > 13 ? wake * 150 >> 8 : (front > 0 ? 40 : 0));
            }
            px = x;
            py = y;
        }
        if (r == 2)
            for (int i = 0; i < 48; i++) {
                int th = i * 65536 / 48 + amb_ph(ms, 900000u), ex = (RA[r] + 7) * amb_cos(th) >> 7,
                    ey = (RB[r] + 2) * amb_sin(th) >> 7;
                int x = CX * 256 + amb_m15(ex, cr) - amb_m15(ey, sr), y = CY * 256 + amb_m15(ex, sr) + amb_m15(ey, cr);
                amb_dot(x, y, AMB_P(0.6), 0xA898F0u, amb_sin(th) > 0 ? (i % 4 ? 50 : 110) : (i % 4 ? 20 : 45));
            }
        int ex = RA[r] * amb_cos(sat) >> 7, ey = RB[r] * amb_sin(sat) >> 7;
        int x = CX * 256 + amb_m15(ex, cr) - amb_m15(ey, sr), y = CY * 256 + amb_m15(ex, sr) + amb_m15(ey, cr);
        int ddx = (x >> 4) - CX * 16, ddy = (y >> 4) - CY * 16;
        if (amb_sin(sat) > 0 || ddx * ddx + ddy * ddy > (PR + 3) * (PR + 3) * 256) {
            unsigned c = r == 1 ? AMB_AMBER : r == 0 ? 0xBFF0FFu : 0xD0C8FFu;
            amb_dot(x, y, AMB_P(4.5), c, 50);
            amb_dot(x, y, AMB_P(1.3), c, 240);
        }
    }
}

/* ===================================================================================================
   1 Relief: a slowly breathing terrain; contour lines of light over a faint height tint */

enum { RF_S = 8, RF_NX = 61, RF_NY = 35 };

static void amb_relief(uint32_t ms) {
    static const unsigned tint[] = {0x08071Au, 0x0B0D26u, 0x101736u, 0x17183Fu, 0x221A48u, 0x33204Eu, 0x47284Eu};
    static const unsigned lvl[] = {0x3E6FB0u, 0x5C8FD8u, 0x8E8CF0u, 0xB4A4FFu, 0xE0A0C8u, AMB_CORAL, AMB_AMBER};
    static unsigned short tl[257][3];
    static unsigned lvc[14];
    static int ready;
    int (*hf)[RF_NX] = (int (*)[RF_NX])(void *)amb_col; /* 61x35 heights (Q12, 1.0 = 4096) in the column scratch */
    int i, j, y;
    if (!ready) {
        for (i = 0; i <= 256; i++) {
            float u = (float)(i > 255 ? 255 : i) / 255.0f * 6.0f;
            int k = (int)u;
            k = k > 5 ? 5 : k;
            for (int ch = 0; ch < 3; ch++) {
                int sh = 16 - 8 * ch;
                float a = (float)(tint[k] >> sh & 255u), b = (float)(tint[k + 1] >> sh & 255u);
                tl[i][ch] = (unsigned short)((a + (b - a) * (u - (float)k)) * 256.0f);
            }
        }
        for (i = 0; i < 14; i++)
            lvc[i] = amb_ramp(lvl, 7, i * 65536 / 13);
        ready = 1;
    }
    int p1 = amb_ph(ms, 97000u), p2 = amb_ph(ms, 131000u), p3 = amb_ph(ms, 71000u), p4 = amb_ph(ms, 57000u);
    for (j = 0; j < RF_NY; j++)
        for (i = 0; i < RF_NX; i++) {
            int X = i * RF_S, Y = j * RF_S;
            int h = (AMB_F(0.48 / 16) * amb_sin(X * AMB_F(0.0021) + Y * AMB_F(0.0011) + p1) +
                     AMB_F(0.34 / 16) * amb_sin(-X * AMB_F(0.0013) + Y * AMB_F(0.0033) + p2 + AMB_F(0.3)) +
                     AMB_F(0.2 / 16) * amb_sin(X * AMB_F(0.0046) - Y * AMB_F(0.0021) - p3 + AMB_F(0.6)) +
                     AMB_F(0.13 / 16) * amb_sin(X * AMB_F(0.003) + Y * AMB_F(0.0061) + p4)) >> 15;
            int dx = (X - 350) * 1024 / 170, dy = (Y - 175) * 1024 / 120;
            unsigned q = ((unsigned)(dx * dx + dy * dy) + 8192) >> 14;
            hf[j][i] = h + (q < 1024u ? amb_g2[q] * 3072 >> 16 : 0) - 1024; /* hump of 0.75, minus 0.25 */
        }
    amb_set_base(0);
    for (y = 0; y < 272; y++) { /* the tint is smooth: it lives on the 8 px background knots */
        int jy = y / RF_S, fy = y % RF_S;
        for (i = 0; i < RF_NX; i++) {
            int h = hf[jy][i] + (hf[jy + 1][i] - hf[jy][i]) * fy / RF_S;
            int v = (h + 4915) * 90 / 16, t = v >> 8, f = v & 255; /* tint index (h + 1.2) * 90, Q8 */
            if (t < 0)
                t = 0, f = 0;
            if (t > 255)
                t = 255, f = 0;
            amb_kn[i][0] = tl[t][0] + ((tl[t + 1][0] - tl[t][0]) * f >> 8);
            amb_kn[i][1] = tl[t][1] + ((tl[t + 1][1] - tl[t][1]) * f >> 8);
            amb_kn[i][2] = tl[t][2] + ((tl[t + 1][2] - tl[t][2]) * f >> 8);
        }
        amb_kflat = 0;
        amb_flush(y);
    }
    /* contours by marching squares */
    int sweep = (amb_ph(ms, 53000u) * 900 >> 16) - 210;
    for (j = 0; j < RF_NY - 1; j++)
        for (i = 0; i < RF_NX - 1; i++) {
            int a = hf[j][i], b = hf[j][i + 1], c = hf[j + 1][i + 1], d = hf[j + 1][i];
            int mn = a, mx = a;
            mn = b < mn ? b : mn;
            mn = c < mn ? c : mn;
            mn = d < mn ? d : mn;
            mx = b > mx ? b : mx;
            mx = c > mx ? c : mx;
            mx = d > mx ? d : mx;
            if (mx < -4096 || mn >= -4096 + 13 * 737)
                continue;
            int X0 = i * RF_S * 256, Y0 = j * RF_S * 256, S = RF_S * 256;
            int boost = amb_gauss(((i * RF_S + j * RF_S / 2) - sweep) * 256 / 120) * 70 >> 16;
            for (int k = 0; k < 14; k++) {
                int L = -4096 + k * 737; /* -1.0 + 0.18 k */
                if (L < mn || L >= mx)
                    continue;
                int ex[4], ey[4], e[4], n = 0;
                e[0] = (a > L) != (b > L);
                if (e[0])
                    ex[0] = X0 + S * (L - a) / (b - a), ey[0] = Y0, n++;
                e[1] = (b > L) != (c > L);
                if (e[1])
                    ex[1] = X0 + S, ey[1] = Y0 + S * (L - b) / (c - b), n++;
                e[2] = (d > L) != (c > L);
                if (e[2])
                    ex[2] = X0 + S * (L - d) / (c - d), ey[2] = Y0 + S, n++;
                e[3] = (a > L) != (d > L);
                if (e[3])
                    ex[3] = X0, ey[3] = Y0 + S * (L - a) / (d - a), n++;
                int idx = (k % 4) == 2, al = (idx ? 150 : 52 + k * 40 / 13) + boost, gl = idx ? 70 : 0;
                if (n == 2) {
                    int p = -1, q = -1;
                    for (int m = 0; m < 4; m++)
                        if (e[m]) {
                            if (p < 0)
                                p = m;
                            else
                                q = m;
                        }
                    amb_seg(ex[p], ey[p], ex[q], ey[q], lvc[k], al, al, gl);
                } else if (n == 4) {
                    int same = ((a + b + c + d) / 4 > L) == (a > L);
                    amb_seg(ex[0], ey[0], ex[same ? 1 : 3], ey[same ? 1 : 3], lvc[k], al, al, gl);
                    amb_seg(ex[2], ey[2], ex[same ? 3 : 1], ey[same ? 3 : 1], lvc[k], al, al, gl);
                }
            }
        }
    int peaks = 0; /* summits */
    for (j = 1; j < RF_NY - 1 && peaks < 4; j++)
        for (i = 1; i < RF_NX - 1 && peaks < 4; i++) {
            int v = hf[j][i];
            if (v < 3891 || hf[j][i - 1] >= v || hf[j][i + 1] >= v || hf[j - 1][i] >= v || hf[j + 1][i] >= v)
                continue;
            amb_dot(i * RF_S * 256, j * RF_S * 256, AMB_P(6), AMB_AMBER, 30);
            amb_dot(i * RF_S * 256, j * RF_S * 256, AMB_P(1.2), AMB_AMBER, 210);
            peaks++;
        }
}

/* ===================================================================================================
   2 Aurora: tall curtains of mint and cyan light fading into violet, above a dark ridge */

static void amb_aurora(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x07061Au}, {140, 0x0A0B24u}, {240, 0x0A1229u}};
    static short hill[480], cs[60][4];
    static int lut[2][65][3], ready;
    /* per ribbon and column: bottom edge (Q8), inverse length | length << 16, intensity */
    int *yb0 = amb_col[0], *il0 = amb_col[1], *in0 = amb_col[2], *yb1 = amb_col[3], *il1 = amb_col[4],
        *in1 = amb_col[5];
    int t1 = amb_ph(ms, 61000u), t2 = amb_ph(ms, 37000u), t3 = amb_ph(ms, 23000u), t4 = amb_ph(ms, 89000u);
    int x, y;
    if (!ready) {
        static const unsigned c0[] = {AMB_MINT, 0x7FE8E0u, 0x5FB0E0u, AMB_VIOLET, 0x3A2070u};
        static const unsigned c1[] = {0x9FE0FFu, 0x6FA8E8u, 0x7A5AC8u, 0x4A2E80u, 0x2A1B4Au};
        for (int r = 0; r < 2; r++)
            for (int i = 0; i <= 64; i++) {
                float u = (float)(i > 63 ? 63 : i) / 63.0f, e0 = r ? 0.14f : 0.09f;
                float p = (u < e0 ? (r ? 0.0f : 0.15f) + (r ? 1.0f : 0.85f) * u / e0 * u / e0 : amb_fexp(-(u - e0) * 2.6f)) *
                          (1.0f - u) * (1.0f - u * 0.5f);
                unsigned c = amb_ramp(r ? c1 : c0, 5, (int)(u * 65536.0f));
                lut[r][i][0] = (int)((float)(c >> 16 & 255u) * p * 256.0f);
                lut[r][i][1] = (int)((float)(c >> 8 & 255u) * p * 256.0f);
                lut[r][i][2] = (int)((float)(c & 255u) * p * 256.0f);
            }
        ready = 1;
    }
    for (x = 0; x < 480; x++) {
        int y0 = 204 * 256 - x * 13 + (16 * 256 * amb_sin(x * AMB_F(0.0017) + t1) >> 15) +
                 (9 * 256 * amb_sin(x * AMB_F(0.0047) - t2) >> 15) +
                 (3 * 256 * amb_sin(x * AMB_F(0.0111) + t3 + AMB_F(0.4)) >> 15);
        int l0 = 118 + (34 * amb_sin(x * AMB_F(0.0031) - t3 + AMB_F(0.4)) >> 15);
        int e1 = (32768 + amb_sin(x * AMB_F(0.0029) + t4)) >> 1, e2 = (32768 + amb_sin(x * AMB_F(0.0013) - t1 + AMB_F(0.2))) >> 1;
        int env0 = 1638 + (int)((long long)31130 * (e1 * e1 >> 15) * (9830 + (22938 * e2 >> 15)) >> 30);
        int ray0 = 22938 + (amb_sin(x * AMB_F(0.037) + 3 * t2) * 4 / 33) + (amb_sin(x * AMB_F(0.071) - 5 * t1) / 10) +
                   (amb_sin(x * AMB_F(0.113) + 2 * t3) * 2 / 25);
        yb0[x] = y0;
        il0[x] = 16384 / l0 | l0 << 16;
        in0[x] = (int)((long long)env0 * ray0 * 96000 >> 30);
        int y1 = 130 * 256 - x * 10 + (16 * 256 * amb_sin(x * AMB_F(0.0023) - t4 + AMB_F(0.2)) >> 15) +
                 (6 * 256 * amb_sin(x * AMB_F(0.006) + t3) >> 15);
        int l1 = 48 + (16 * amb_sin(x * AMB_F(0.004) + t1) >> 15);
        int env1 = amb_smooth(x, 140, 330);
        int ray1 = 18022 + (amb_sin(x * AMB_F(0.049) - 2 * t3) >> 2) + (amb_sin(x * AMB_F(0.097) + 3 * t1) / 5);
        yb1[x] = y1;
        il1[x] = 16384 / l1 | l1 << 16;
        in1[x] = (int)((long long)env1 * (ray1 * ray1 >> 15) * 26000 >> 23);
        hill[x] = (short)(240 + (9 * amb_sin(x * AMB_F(0.0023) + AMB_F(0.11)) >> 15) +
                          (4 * amb_sin(x * AMB_F(0.0071) + AMB_F(0.3)) >> 15) + (7 * amb_sin(x * AMB_F(0.0011) + AMB_F(0.6)) >> 15));
    }
    int hmax = 0;
    for (int c = 0; c < 60; c++) { /* per 8 px cell: rows where a ribbon or the ridge edge needs pixels */
        int t = 272, bo = 0, h0 = 272, h1 = 0;
        for (x = c * 8; x < c * 8 + 8; x++) {
            int l0 = il0[x] >> 16, l1 = il1[x] >> 16, e;
            if (in0[x] > 0) {
                e = (yb0[x] >> 8) - l0;
                t = e < t ? e : t;
                e = (yb0[x] >> 8) + 7;
                bo = e > bo ? e : bo;
            }
            if (in1[x] > 0) {
                e = (yb1[x] >> 8) - l1;
                t = e < t ? e : t;
                e = (yb1[x] >> 8) + 1;
                bo = e > bo ? e : bo;
            }
            h0 = hill[x] - 1 < h0 ? hill[x] - 1 : h0;
            h1 = hill[x] + 1 > h1 ? hill[x] + 1 : h1;
        }
        cs[c][0] = (short)t;
        cs[c][1] = (short)bo;
        cs[c][2] = (short)h0;
        cs[c][3] = (short)h1;
        hmax = h1 > hmax ? h1 : hmax;
    }
    amb_glow(0, 300, 236, 300, 40);
    amb_glow(1, 330, 40, 240, 60);
    for (y = 0; y < 272; y++) {
        amb_grad(sky, 3, y);
        amb_glow_row(0, y, 0x123A44u, 90, 0);
        amb_glow_row(1, y, AMB_HAZE, 100, 0);
        unsigned hc = amb_mix(0x070818u, 0x05050Fu, (y - 230) * 6);
        if (y > hmax) { /* below the ridge everywhere: plain ground */
            amb_set_base(hc);
            amb_flush(y);
            continue;
        }
        int yy = y << 8;
        for (int c = 0; c < 60; c++) {
            int rib = y >= cs[c][0] && y < cs[c][1], edge = y >= cs[c][2];
            if (!rib && !edge)
                continue;
            amb_touch(c * 8, c * 8 + 8);
            int *a = amb_acc + c * 24;
            for (x = c * 8; x < c * 8 + 8; x++, a += 3) {
                if (y > hill[x]) { /* inside the ridge */
                    amb_setw(x, hc, 65536);
                    if (y == hill[x] + 1)
                        amb_addw(x, AMB_MINT, 2500);
                    continue;
                }
                if (rib) {
                    int d = yb0[x] - yy;
                    if (d > -1536 && d < (il0[x] >> 16) << 8) {
                        if (d >= 0) {
                            int t = d * (il0[x] & 0xFFFF) >> 16, w = in0[x];
                            const int *l = lut[0][t > 64 ? 64 : t];
                            a[0] += (int)((long long)l[0] * w >> 16);
                            a[1] += (int)((long long)l[1] * w >> 16);
                            a[2] += (int)((long long)l[2] * w >> 16);
                        } else
                            amb_addw(x, AMB_MINT, (int)((long long)in0[x] * amb_g2[d * d / 6400] >> 19));
                    }
                    d = yb1[x] - yy;
                    if (d >= 0 && d < (il1[x] >> 16) << 8 && in1[x]) {
                        int t = d * (il1[x] & 0xFFFF) >> 16, w = in1[x];
                        const int *l = lut[1][t > 64 ? 64 : t];
                        a[0] += (int)((long long)l[0] * w >> 16);
                        a[1] += (int)((long long)l[1] * w >> 16);
                        a[2] += (int)((long long)l[2] * w >> 16);
                    }
                }
                if (y >= hill[x] - 1) {
                    amb_setw(x, hc, y >= hill[x] ? 65536 : 32768);
                    if (y == hill[x])
                        amb_addw(x, AMB_MINT, 7000);
                }
            }
        }
        amb_flush(y);
    }
    amb_floor = hill;
    amb_stars(90, 77u, 240, ms, 140);
    amb_floor = 0;
}

/* ===================================================================================================
   3 Lichtlinie: one thread of light drifting across the dark, its colour shifting along the way,
   a dim echo trailing behind and a faint sheen beneath it */

static int amb_lumen_y(int x, uint32_t ms) { /* Q8 */
    return 178 * 256 - x * 19 + (22 * 256 * amb_sin(x * AMB_F(0.0016) + amb_ph(ms, 83000u)) >> 15) +
           (12 * 256 * amb_sin(x * AMB_F(0.0029) - amb_ph(ms, 51000u) + AMB_F(0.35)) >> 15) +
           (7 * 256 * amb_sin(x * AMB_F(0.0052) + amb_ph(ms, 131000u) + AMB_F(0.7)) >> 15);
}

static void amb_lichtlinie(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x09081Au}, {180, 0x0A0B22u}, {271, 0x0B1128u}};
    static const unsigned path[] = {AMB_CYAN, AMB_LAVENDER, 0xE8A0C0u, AMB_CORAL, AMB_AMBER};
    static unsigned short core[64], echo[64], rs[65];
    static int ready;
    int *yc = amb_col[0], *kp = amb_col[1], *in = amb_col[2], *ye = amb_col[3], *cb = amb_col[5];
    unsigned *colx = (unsigned *)amb_col[4];
    int x, y, ymin = 272, ymax = 0;
    if (!ready) { /* over distance in 1/4 px: the sharp thread and the echo; the wide glow goes on the knots */
        for (int i = 0; i < 64; i++) {
            float d = (float)i / 4.0f, c = d < 1.1f ? 1.0f - d / 1.1f : 0.0f;
            core[i] = (unsigned short)(65535.0f * (0.62f * c + 0.30f * amb_fexp(-d * d / 9.0f)));
            echo[i] = (unsigned short)(65535.0f * (0.25f * (d < 1.0f ? 1.0f - d : 0.0f) + 0.10f * amb_fexp(-d * d / 12.0f)));
        }
        for (int i = 0; i <= 64; i++) /* 256 / sqrt(1 + s^2), s = i / 16 */
            rs[i] = (unsigned short)(1048576 / amb_isqrt((unsigned)(256 + i * i) << 16));
        ready = 1;
    }
    int crest = (amb_ph(ms, 47000u) * 760 >> 16) - 140, prev = amb_lumen_y(-1, ms);
    for (x = 0; x < 480; x++) {
        int v = amb_lumen_y(x, ms), s = v - prev;
        prev = v;
        yc[x] = v;
        ye[x] = amb_lumen_y(x, ms - 3200u);
        s = (s < 0 ? -s : s) >> 4;
        kp[x] = rs[s > 64 ? 64 : s];
        in[x] = 174 + (82 * amb_gauss((x - crest) * 256 / 150) >> 16);
        colx[x] = amb_ramp(path, 5, x * 65536 / 479);
        if (v >> 8 < ymin)
            ymin = v >> 8;
        if (v >> 8 > ymax)
            ymax = v >> 8;
    }
    for (int c = 0; c < 60; c++) { /* per 8 px cell: y range of thread and echo, Q8 */
        int lo = c * 8 - 1 < 0 ? 0 : c * 8 - 1, hi = c * 8 + 9 > 480 ? 480 : c * 8 + 9;
        int a0 = yc[lo], a1 = a0, e0 = ye[lo], e1 = e0;
        for (x = lo + 1; x < hi; x++) {
            a0 = yc[x] < a0 ? yc[x] : a0;
            a1 = yc[x] > a1 ? yc[x] : a1;
            e0 = ye[x] < e0 ? ye[x] : e0;
            e1 = ye[x] > e1 ? ye[x] : e1;
        }
        cb[c * 4] = a0 - 16 * 256;
        cb[c * 4 + 1] = a1 + 16 * 256;
        cb[c * 4 + 2] = e0 - 16 * 256;
        cb[c * 4 + 3] = e1 + 16 * 256;
    }
    amb_glow(0, 330, 272, 260, 90);
    amb_glow(1, 120, 230, 160, 60);
    for (y = 0; y < 272; y++) {
        amb_grad(sky, 3, y);
        amb_glow_row(0, y, AMB_DEEP, 220, 0);
        amb_glow_row(1, y, AMB_HAZE, 110, 0);
        int yy = y << 8;
        if (y > ymin - 52 && y < ymax + 122) { /* wide glow and the sheen beneath: smooth, on the knots */
            for (int k = 0; k <= 60; k++) {
                x = k * 8 > 479 ? 479 : k * 8;
                int d = yy - yc[x], ad = (d < 0 ? -d : d) * kp[x] >> 8, w = 0;
                if (ad < 48 << 8)
                    w = (4915 * amb_gauss(ad * 59 >> 10) >> 16) * in[x] >> 8;
                if (d > 0 && d < 120 << 8)
                    w += (5200 - d / 6) * in[x] >> 8;
                if (w > 0) {
                    unsigned c = colx[x];
                    amb_kn[k][0] += (int)(c >> 16 & 255u) * w >> 8;
                    amb_kn[k][1] += (int)(c >> 8 & 255u) * w >> 8;
                    amb_kn[k][2] += (int)(c & 255u) * w >> 8;
                }
            }
            amb_kflat = 0;
        }
        for (int c = 0; c < 60; c++) { /* the thread and its echo, per pixel where they are near */
            const int *q = cb + c * 4;
            int th = yy > q[0] && yy < q[1], ec = yy > q[2] && yy < q[3];
            if (!th && !ec)
                continue;
            amb_touch(c * 8, c * 8 + 8);
            for (x = c * 8; x < c * 8 + 8; x++) {
                int w = 0;
                if (th) {
                    int d = yy - yc[x], ad = (d < 0 ? -d : d) * kp[x] >> 8;
                    if (ad < 16 << 8)
                        w = core[ad >> 6] * in[x] >> 8;
                }
                if (ec) {
                    int de = yy - ye[x];
                    de = de < 0 ? -de : de;
                    if (de < 16 << 8)
                        w += echo[de >> 6];
                }
                if (w > 0)
                    amb_addw(x, colx[x], w);
            }
        }
        amb_flush(y);
    }
    amb_stars(24, 301u, 120, ms, 70);
}

/* ===================================================================================================
   4 Sternbahnen: star trails wheeling slowly around a pole beyond the top-right corner */

static void amb_sternbahnen(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x0A0920u}, {150, 0x0D0E2Cu}, {250, 0x121A3Au}};
    static short ridge[480];
    const int PX = 420 * 256, PY = -46 * 256;
    int x, y;
    for (x = 0; x < 480; x++)
        ridge[x] = (short)(250 + (8 * amb_sin(x * AMB_F(0.0019) + AMB_F(0.62)) >> 15) +
                           (5 * amb_sin(x * AMB_F(0.0057) + AMB_F(0.1)) >> 15) + (2 * amb_sin(x * AMB_F(0.017)) >> 15));
    amb_glow(0, 140, 262, 260, 46);
    amb_glow(1, 380, 272, 220, 70);
    for (y = 0; y < 272; y++) {
        amb_grad(sky, 3, y);
        amb_glow_row(0, y, 0x4A2A6Au, 150, 0);
        amb_glow_row(1, y, AMB_DEEP, 200, 0);
        if (y >= 236) {
            amb_touch(0, 480);
            for (x = 0; x < 480; x++)
                if (y >= ridge[x]) {
                    amb_setw(x, 0x06051Au, 65536);
                    if (y == ridge[x])
                        amb_addw(x, AMB_VIOLET, 9000);
                }
        }
        amb_flush(y);
    }
    amb_floor = ridge;
    int spin = amb_ph(ms, 1080000u); /* one turn in 18 minutes */
    for (int i = 0; i < 270; i++) {
        unsigned u = (unsigned)i;
        int m = amb_rnd(u, 11), r = 28 * 256 + (int)((long long)560 * 256 * amb_isqrt((unsigned)amb_rnd(u, 12) << 16) >> 16);
        int a0 = amb_rnd(u, 13) + spin, len = AMB_F(0.028) + (3932 * amb_rnd(u, 14) >> 16), hue = amb_rnd(u, 15);
        unsigned c = hue < 3277 ? AMB_CORAL : hue < 5898 ? AMB_AMBER : hue < 16384 ? 0xA8E8FFu : 0xD6D0FFu;
        int m3 = (int)(((long long)m * m >> 16) * m >> 16), peak = 34 + (170 * m3 >> 16);
        if (hue < 5898)
            peak = peak * 3 / 2 + 30;
        int n = (r >> 8) * len / 62584 + 2; /* about one segment per 6 px of arc */
        int px = 0, py = 0, pa = 0;
        for (int k = 0; k <= n; k++) {
            int th = a0 + len * k / n;
            int x1 = PX + amb_m15(r, amb_cos(th)), y1 = PY + amb_m15(r, amb_sin(th)), a = peak * k * k / (n * n);
            if (k && !((x1 < -1024 && px < -1024) || (x1 > 123904 && px > 123904) || (y1 < -1024 && py < -1024) ||
                       (y1 > 70656 && py > 70656)))
                amb_seg(px, py, x1, y1, c, pa, a, peak > 110 ? 45 : 0);
            px = x1;
            py = y1;
            pa = a;
        }
        if (peak > 70)
            amb_dot(px, py, AMB_P(0.9), c, peak / 2);
    }
    amb_floor = 0;
}

/* ===================================================================================================
   5 Gezeiten: layered tide bands, indigo to teal to peach, bright edges over fading fills */

enum { GZ_N = 5, GZ_D = 96 };

static unsigned short amb_gz_fill[GZ_N][GZ_D][3];

/* colour of the tide at column x, row yy (Q8), without the edge lines; sky: what lies behind.
   Returns the lowest band whose edge line can still show at this pixel. */
static int amb_gz_px(const int (*ye)[480], int x, int yy, const int *sky, int *o) {
    int k, d = 0;
    for (k = GZ_N - 1; k >= 0; k--) {
        d = yy - ye[k][x];
        if (d > -128)
            break;
    }
    if (k < 0) {
        o[0] = sky[0];
        o[1] = sky[1];
        o[2] = sky[2];
        return 0;
    }
    int dp = d >> 8, fr = d < 0 ? 0 : d & 255;
    dp = dp < 0 ? 0 : dp >= GZ_D - 1 ? GZ_D - 2 : dp;
    const unsigned short *f = amb_gz_fill[k][dp], *f1 = amb_gz_fill[k][dp + 1];
    int r = f[0] + ((f1[0] - f[0]) * fr >> 8), g = f[1] + ((f1[1] - f[1]) * fr >> 8), b = f[2] + ((f1[2] - f[2]) * fr >> 8);
    if (d >= 128) {
        o[0] = r;
        o[1] = g;
        o[2] = b;
        return k;
    }
    int al = d + 128, br = sky[0], bg = sky[1], bb = sky[2]; /* anti-aliased edge over what lies behind */
    if (k > 0) {
        int d2 = yy - ye[k - 1][x];
        if (d2 > -128) {
            int dq = d2 >> 8;
            const unsigned short *f2 = amb_gz_fill[k - 1][dq < 0 ? 0 : dq >= GZ_D ? GZ_D - 1 : dq];
            br = f2[0];
            bg = f2[1];
            bb = f2[2];
        }
    }
    o[0] = br + ((r - br) * al >> 8);
    o[1] = bg + ((g - bg) * al >> 8);
    o[2] = bb + ((b - bb) * al >> 8);
    return k > 0 ? k - 1 : 0;
}

static void amb_gezeiten(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x09081Au}, {120, 0x0C0B24u}, {200, 0x100E2Eu}};
    static const int base[GZ_N] = {140, 162, 183, 205, 228};
    static const unsigned top[GZ_N] = {0x3A2B76u, 0x3B4A9Au, 0x2B69A2u, 0x2A8792u, 0xB08E86u};
    static const unsigned deep[GZ_N] = {0x1A1442u, 0x1B2156u, 0x14305Au, 0x123A4Cu, 0x141A2Eu};
    static const unsigned line[GZ_N] = {0xA08CF4u, 0x93A8FFu, 0x86D4FFu, AMB_MINT, AMB_CORAL};
    static unsigned short lk[64];
    static short span[GZ_N][60][2]; /* per band and 8 px cell (both knots included): edge y range in px */
    static int sk[61][3], ready;
    int x, y, ymin = 272;
    if (!ready) {
        for (int k = 0; k < GZ_N; k++)
            for (int d = 0; d < GZ_D; d++) {
                float u = (float)d / (k == GZ_N - 1 ? 62.0f : 56.0f);
                float m = u > 1.0f ? 1.0f : u * (2.0f - u), sheen = 0.22f * amb_fexp(-(float)d / 4.0f);
                for (int ch = 0; ch < 3; ch++) {
                    int sh = 16 - 8 * ch;
                    float a = (float)(top[k] >> sh & 255u), b = (float)(deep[k] >> sh & 255u), l = (float)(line[k] >> sh & 255u);
                    float v = a + (b - a) * m;
                    amb_gz_fill[k][d][ch] = (unsigned short)((v + (l - v) * sheen) * 256.0f);
                }
            }
        for (int i = 0; i < 64; i++) {
            float d = (float)i / 16.0f, c = d < 1.0f ? 1.0f - d : 0.0f;
            lk[i] = (unsigned short)(65535.0f * (0.78f * c + 0.22f * amb_fexp(-d * d / 2.2f)));
        }
        ready = 1;
    }
    int(*ye)[480] = amb_col, *li = amb_col[GZ_N]; /* edge heights (Q8) per band, line intensity */
    int tide = 5 * 256 * amb_sin(amb_ph(ms, 180000u)) >> 15;
    for (int k = 0; k < GZ_N; k++) {
        int q1 = amb_ph(ms, 71000u + 9000u * (unsigned)k) + k * AMB_F(0.21),
            q2 = amb_ph(ms, 43000u + 5000u * (unsigned)k) - k * AMB_F(0.37),
            q3 = amb_ph(ms, 29000u + 3000u * (unsigned)k) + k * AMB_F(0.13);
        int b = base[k] * 256 + (tide * (154 + 26 * k) >> 8), a1 = 13 * 256 - k * 256, a2 = 7 * 256 - k * 154;
        for (x = 0; x < 480; x++) {
            int v = b + amb_m15(a1, amb_sin(x * AMB_F(0.0019) + q1)) + amb_m15(a2, amb_sin(x * AMB_F(0.0041) - q2)) +
                    amb_m15(768, amb_sin(x * AMB_F(0.0067) + q3));
            ye[k][x] = v;
            if (v >> 8 < ymin)
                ymin = v >> 8;
        }
        for (int c = 0; c < 60; c++) {
            int lo = ye[k][c * 8], hi = lo;
            for (x = c * 8 + 1; x <= c * 8 + 8 && x < 480; x++) {
                lo = ye[k][x] < lo ? ye[k][x] : lo;
                hi = ye[k][x] > hi ? ye[k][x] : hi;
            }
            span[k][c][0] = (short)(lo >> 8);
            span[k][c][1] = (short)((hi + 255) >> 8);
        }
    }
    int sp = amb_ph(ms, 67000u);
    for (x = 0; x < 480; x++)
        li[x] = 184 + (72 * amb_sin(x * AMB_F(0.0027) - sp) >> 15);
    amb_glow(0, 360, 150, 200, 60);
    for (y = 0; y < 272; y++) {
        amb_grad(sky, 3, y);
        amb_glow_row(0, y, AMB_HAZE, 120, 0);
        if (y >= ymin - 5) {
            /* The fills are smooth: their colour at every 8th column goes on the knots. Cells crossed by an
               edge are drawn per pixel; cells near a line only add the line. */
            int yy = y << 8, kf[61];
            __builtin_memcpy(sk, amb_kn, sizeof sk);
            for (int k = 0; k <= 60; k++)
                kf[k] = amb_gz_px(ye, k * 8 > 479 ? 479 : k * 8, yy, sk[k], amb_kn[k]);
            amb_kflat = 0;
            for (int c = 0; c < 60; c++) {
                int em = 0, lm = 0;
                for (int j = 0; j < GZ_N; j++) {
                    int lo = span[j][c][0], hi = span[j][c][1];
                    em |= (y >= lo - 3 && y <= hi + 3) << j;
                    lm |= (y >= lo - 4 && y <= hi + 4) << j;
                }
                if (!lm)
                    continue;
                amb_touch(c * 8, c * 8 + 8);
                for (x = c * 8; x < c * 8 + 8; x++) {
                    int full = kf[c];
                    if (em) {
                        int f = x & 7, s3[3], o[3], bq[3], *a = amb_acc + x * 3;
                        for (int ch = 0; ch < 3; ch++)
                            s3[ch] = (sk[c][ch] * 8 + (sk[c + 1][ch] - sk[c][ch]) * f) >> 3;
                        full = amb_gz_px(ye, x, yy, s3, o);
                        amb_bg3(x, bq);
                        a[0] = o[0] - bq[0];
                        a[1] = o[1] - bq[1];
                        a[2] = o[2] - bq[2];
                    }
                    for (int mk = lm >> full << full; mk; mk &= mk - 1) { /* bands >= full near this row */
                        int j = __builtin_ctz((unsigned)mk), dd = yy - ye[j][x];
                        dd = dd < 0 ? -dd : dd;
                        if (dd < 4 << 8)
                            amb_addw(x, line[j], lk[dd >> 4] * li[x] >> 8);
                    }
                }
            }
        }
        amb_flush(y);
    }
    amb_stars(30, 505u, 110, ms, 80);
}

/* ===================================================================================================
   6 Dämmerung: a low sun on the horizon, violet dusk above, light breaking into lines on the water */

static void amb_daemmerung(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x09081Au}, {70, 0x110D2Cu}, {130, 0x24183Eu}, {165, 0x40214Au}, {178, 0x5A2A4Eu}};
    static const AmbStop sea[] = {{179, 0x1E1236u}, {215, 0x120D28u}, {271, 0x08081Au}};
    static const short cy[4] = {132, 148, 159, 168}, cl0[4] = {170, 120, 150, 90}, ca[4] = {26, 41, 56, 67};
    enum { H0 = 178, SX = 322, SR = 21, SY = H0 + 7 };
    int breath = 256 + (15 * amb_sin(amb_ph(ms, 23000u)) >> 15) + (8 * amb_sin(amb_ph(ms, 61000u)) >> 15);
    int x, y, *litx = amb_col[0], ccx[4];
    amb_glow(0, SX, H0, 210, 64);
    amb_glow(1, SX, H0, 64, 22);
    amb_glow(2, SX - 40, H0 - 50, 300, 80);
    amb_glow(3, SX, H0, 150, 26);
    amb_glow(4, SX, H0, 260, 6);
    for (x = 0; x < 480; x++)
        litx[x] = 90 + (166 * amb_gauss((x - SX) * 256 / 160) >> 16);
    for (int i = 0; i < 4; i++) /* cloud centres, Q8 */
        ccx[i] = 60 * 256 + (420 * amb_ph(ms + (uint32_t)i * 77000u, 240000u + (uint32_t)i * 50000u) >> 8);
    for (y = 0; y < 272; y++) {
        if (y <= H0) {
            amb_grad(sky, 5, y);
            amb_glow_row(0, y, AMB_EMBER, 120 * breath >> 8, 0);
            amb_glow_row(1, y, AMB_AMBER, 150 * breath >> 8, 0);
            amb_glow_row(2, y, AMB_VIOLET, 60, 0);
            for (int i = 0; i < 4; i++) { /* thin clouds lit from below */
                int wy = amb_gauss((y - cy[i]) * 256 * 10 / 17) * ca[i] >> 8;
                if (wy < 64)
                    continue;
                int len = cl0[i], lo = (ccx[i] >> 8) - len, hi = (ccx[i] >> 8) + len, rl = 65536 / len;
                unsigned cc = i < 2 ? 0x8A6AB8u : AMB_CORAL;
                amb_touch(lo, hi + 1);
                for (x = lo < 0 ? 0 : lo; x <= hi && x < 480; x++) {
                    int u = (x * 256 - ccx[i]) * rl >> 16, w = 256 - (u * u >> 8);
                    if (w > 0)
                        amb_addw(x, cc, ((w * w >> 8) * wy >> 8) * litx[x] >> 8);
                }
            }
            int dy = y - SY; /* the sun, half sunk */
            if (dy > -SR - 2 && y < H0) {
                int hw = amb_isqrt((unsigned)((SR + 1) * (SR + 1) - dy * dy));
                unsigned c = amb_mix(0xFFD6A0u, 0xFF8A60u, (dy + SR) * 256 / (SR + 7));
                amb_touch(SX - hw - 1, SX + hw + 2);
                for (x = SX - hw - 1; x < SX + hw + 2; x++) {
                    int dx = x - SX, cov = 32768 + (SR * SR - dx * dx - dy * dy) * (65536 / (2 * SR));
                    if (cov > 0)
                        amb_setw(x, c, cov > 65536 ? 65536 : cov);
                }
            }
            if (y >= H0 - 1) { /* horizon line */
                amb_touch(0, 480);
                for (x = 0; x < 480; x++)
                    amb_addw(x, AMB_PEACH, (amb_gl[4].gx[x] >> 2) * (y == H0 ? 2 : 1) / 2 + (y == H0 ? 3000 : 0));
            }
        } else {
            amb_grad(sea, 3, y);
            int sh = 3 * amb_sin(y * AMB_F(0.045) + amb_ph(ms, 7000u)) >> 15;
            amb_glow_row(3, y, AMB_EMBER, 90, sh);
            amb_glow_row(2, 2 * H0 - y > 0 ? 2 * H0 - y : 0, AMB_VIOLET, 30, 0);
        }
        amb_flush(y);
    }
    /* reflection lines: narrowing toward the viewer, broken and shimmering */
    for (int i = 0; i < 17; i++) {
        int ly = H0 + 4 + (i * 26 + i * i * 2) / 10;
        if (ly >= 272)
            break;
        int hw = (64 * 256 - i * 845) * (256 + (18 * amb_sin(amb_ph(ms, 9000u + (uint32_t)i * 700u) + i * AMB_F(0.3)) >> 15)) >> 16;
        if (hw <= 0)
            continue;
        int fade = 256 - i * 256 / 18, al = 190 * (fade * fade >> 8) >> 8, k = AMB_F(0.06) + i * AMB_F(0.011);
        int ph = amb_ph(ms, 11000u + (uint32_t)i * 1300u), phs = i & 1 ? ph : -ph, rh = 65536 / hw;
        unsigned c = amb_mix(AMB_AMBER, AMB_CORAL, i * 256 / 12);
        for (x = SX - hw; x <= SX + hw; x++) {
            int u = (x - SX) * rh, w = 65536 - (int)((long long)u * u >> 16);
            if (w <= 0)
                continue;
            int s = (32768 + amb_sin(x * k + phs)) >> 1;
            s = (s * s >> 15) * (19661 + (amb_sin(x * AMB_F(0.013) - ph) * 2 / 5)) >> 15;
            int a = (int)((long long)al * w * (4915 + (s * 27853 >> 15)) >> 31);
            amb_plus(x, ly, c, a);
            amb_plus(x, ly + 1, c, a / 4);
        }
    }
    amb_stars(34, 909u, 120, ms, 90);
}

/* ===================================================================================================
   7 Pendel: a harmonograph drawn in light, slowly decaying toward its centre, then fading and
   starting anew with other frequencies (one drawing every 150 s) */

static void amb_pendel(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x09081Au}, {271, 0x0C0C26u}};
    static const unsigned path[] = {AMB_CORAL, AMB_AMBER, 0xE0A8D0u, AMB_LAVENDER, AMB_CYAN, AMB_MINT};
    static const int RX[4] = {2, 3, 3, 4}, RY[4] = {3, 2, 4, 3};
    static unsigned pc[65];
    static int ready;
    /* time t runs 0..11 units in STEPS steps of 1/300 */
    enum { CYC = 150000, DRAW = 112000, CX = 322, CY = 146, AX = 116, AY = 94, STEPS = 3300 };
    if (!ready) {
        for (int i = 0; i <= 64; i++)
            pc[i] = amb_ramp(path, 6, i * 1024);
        ready = 1;
    }
    unsigned cyc = ms / CYC;
    int tc = (int)(ms % CYC), y;
    amb_glow(0, CX, CY, 170, 110);
    amb_glow(1, 120, 272, 260, 80);
    for (y = 0; y < 272; y++) {
        amb_grad(sky, 2, y);
        amb_glow_row(0, y, AMB_HAZE, 200, 0);
        amb_glow_row(1, y, AMB_DEEP, 200, 0);
        amb_flush(y);
    }
    int pick = amb_rnd(cyc, 1) >> 14;
    int fx = RX[pick] << 16, fy = (RY[pick] << 16) + AMB_F(0.006) + (AMB_F(0.012) * amb_rnd(cyc, 2) >> 16);
    int fx2 = (RY[pick] << 16) - AMB_F(0.004), fy2 = (RX[pick] << 16) + (AMB_F(0.008) * amb_rnd(cyc, 3) >> 16);
    /* phases in 2^32 per turn; per-step increments; decay factor per step in Q30 */
    uint32_t p1 = (uint32_t)amb_rnd(cyc, 4) << 16, p2 = (uint32_t)amb_rnd(cyc, 5) << 16,
             p3 = (uint32_t)amb_rnd(cyc, 6) << 16, p4 = (uint32_t)amb_rnd(cyc, 7) << 16;
    uint32_t s1 = (uint32_t)(((uint64_t)fx << 16) / 300), s2 = (uint32_t)(((uint64_t)fx2 << 16) / 300),
             s3 = (uint32_t)(((uint64_t)fy << 16) / 300), s4 = (uint32_t)(((uint64_t)fy2 << 16) / 300);
    int dec = AMB_F(0.1) + (AMB_F(0.04) * amb_rnd(cyc, 8) >> 16);
    uint32_t xq = (uint32_t)(((uint64_t)dec << 14) / 300), ed = (1u << 30) - xq + (uint32_t)((uint64_t)xq * xq >> 31);
    int prog = tc >= DRAW ? 65536 : (int)((int64_t)tc * 65536 / DRAW), rem = 65536 - prog;
    prog = 65536 - (int)((int64_t)rem * rem * 35 / 100 >> 16) - rem * 65 / 100; /* gentle ease-out */
    int g = tc > 135000 ? (CYC - tc) * 256 / 15000 : 256;
    if (tc < 2000)
        g = g * tc / 2000;
    int n = (int)((int64_t)STEPS * prog >> 16), px = 0, py = 0;
    uint32_t e = 1u << 30;
    for (int i = 0; i <= n; i++) {
        int eq = (int)(e >> 14), ax = AX * eq >> 8, ay = AY * eq >> 8; /* amplitudes, Q8 */
        int x = CX * 256 + amb_m15(ax, amb_sin((int)(p1 >> 16)) + (amb_sin((int)(p2 >> 16)) * 9175 >> 15));
        int yy = CY * 256 + amb_m15(ay, amb_sin((int)(p3 >> 16)) + (amb_sin((int)(p4 >> 16)) * 9175 >> 15));
        if (i) {
            int back = n - i, head = back < 150 ? (150 - back) * 256 / 150 : 0;
            head = head * head >> 8;
            int a = (70 + (150 * head >> 8)) * g >> 8;
            amb_seg(px, py, x, yy, pc[i * 64 / STEPS], a, a, head > 51 ? 90 : 0);
        }
        px = x;
        py = yy;
        p1 += s1;
        p2 += s2;
        p3 += s3;
        p4 += s4;
        e = (uint32_t)((uint64_t)e * ed >> 30);
    }
    if (tc < DRAW) {
        amb_dot(px, py, AMB_P(5), AMB_PEACH, 55 * g >> 8);
        amb_dot(px, py, AMB_P(1.3), 0xFFE6D0u, 230 * g >> 8);
    }
}

/* ===================================================================================================
   8 Glut: a bed of embers glowing at the bottom, sparks of light drifting slowly upward */

static void amb_glut(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x09081Au}, {150, 0x100B24u}, {230, 0x1E0F28u}, {271, 0x2A1226u}};
    int *bed = amb_col[0];
    unsigned *bedc = (unsigned *)amb_col[1];
    int b1 = amb_ph(ms, 13000u), b2 = amb_ph(ms, 21000u), b3 = amb_ph(ms, 8000u);
    int br = 256 + (18 * amb_sin(amb_ph(ms, 17000u)) >> 15) + (13 * amb_sin(amb_ph(ms, 29000u) + AMB_F(0.3)) >> 15);
    int x, y;
    for (x = 0; x < 480; x++) {
        int v = 15729 + (amb_sin(x * AMB_F(0.0061) + b1) * 26 / 100) + (amb_sin(x * AMB_F(0.017) - b2) / 5) +
                (amb_sin(x * AMB_F(0.041) + b3) / 10); /* Q15 */
        v = v < 0 ? 0 : v;
        v = (int)((long long)(v * v >> 15) * amb_gauss((x - 300) * 256 / 210) >> 15); /* Q16 */
        bed[x] = v;
        bedc[x] = amb_mix(AMB_EMBER, AMB_AMBER, v > 65535 ? 256 : v >> 8);
    }
    amb_glow(0, 300, 290, 230, 84);
    amb_glow(1, 305, 284, 110, 40);
    amb_glow(2, 220, 250, 300, 120);
    for (y = 0; y < 272; y++) {
        amb_grad(sky, 4, y);
        amb_glow_row(0, y, AMB_EMBER, 110 * br >> 8, 0);
        amb_glow_row(1, y, AMB_AMBER, 90 * br >> 8, 0);
        amb_glow_row(2, y, AMB_VIOLET, 50, 0);
        if (y >= 244) {
            int vf = (y - 244) * (y - 244) * 65536 / (28 * 28);
            amb_touch(0, 480);
            for (x = 0; x < 480; x++)
                amb_addw(x, bedc[x], (int)((long long)bed[x] * vf >> 16) * 3 / 4);
        }
        amb_flush(y);
    }
    for (int i = 0; i < 64; i++) { /* embers; u is the life phase in Q16 */
        unsigned ui = (unsigned)i;
        int m = amb_rnd(ui, 21);
        uint32_t P = 11000u + (uint32_t)(m * 10000 >> 16), tt = ms + (uint32_t)(amb_rnd(ui, 22) * (int)P >> 16);
        unsigned c = tt / P;
        int u = (int)((uint64_t)(tt % P) * 65536 / P);
        int x0 = 300 * 256 + (int)((long long)(amb_rnd(c, ui * 7 + 1) + amb_rnd(c, ui * 7 + 2) + amb_rnd(c, ui * 7 + 3) - 98304) * 170 >> 8);
        int rise = 110 + (150 * amb_rnd(c, ui * 7 + 4) >> 16), drift = (amb_rnd(c, ui * 7 + 5) - 32768) * 70 >> 8;
        int sw = amb_sin((u * 13 / 10) + m * 5);
        int px = x0 + (int)((long long)drift * u >> 16) + (int)((long long)7 * 256 * sw * u >> 31);
        int py = 266 * 256 - (rise * u >> 8);
        int v = 65536 - u, b = (u < 3932 ? u * 256 / 3932 : 256) * (int)((long long)v * v >> 24) >> 8; /* Q8 */
        b = b * (205 + (51 * amb_sin(amb_ph(ms, 900u + (uint32_t)(m * 1500 >> 16))) >> 15)) >> 8;
        unsigned col = u < 26214 ? amb_mix(AMB_AMBER, AMB_CORAL, u * 256 / 26214)
                                 : amb_mix(AMB_CORAL, 0xB070C0u, (u - 26214) * 256 / 39322);
        int r = 179 + (230 * amb_rnd(ui, 23) >> 16);
        amb_dot(px, py, r * 34 / 10, col, b * 38 >> 8);
        amb_dot(px, py, r, col, b * 235 >> 8);
    }
    for (int i = 0; i < 5; i++) { /* short sparks */
        uint32_t P = 5200u + (uint32_t)(amb_rnd((unsigned)i, 31) * 3000 >> 16), tt = ms + (uint32_t)i * 1777u;
        unsigned c = tt / P;
        int ur = (int)((uint64_t)(tt % P) * 65536 / P);
        if (ur > 36045)
            continue;
        int u = (int)((long long)ur * 65536 / 36045), x0 = 240 * 256 + (amb_rnd(c, (unsigned)i + 40) * 140 >> 8),
            dir = amb_rnd(c, (unsigned)i + 50) - 32768;
        int bb = (int)((long long)(65536 - u) * (65536 - u) >> 24), px = 0, py = 0; /* Q8 */
        for (int k = 0; k <= 3; k++) {
            int uu = u - 786 * (3 - k);
            uu = uu < 0 ? 0 : uu;
            int x = x0 + (int)((long long)dir * 90 * uu >> 24) + (int)((long long)dir * 30 * ((long long)uu * uu >> 16) >> 24);
            int yy = 262 * 256 - (190 * uu >> 8);
            if (k)
                amb_seg(px, py, x, yy, 0xFFD9A8u, bb * 50 * (k - 1) >> 8, bb * 50 * k >> 8, 40);
            px = x;
            py = yy;
        }
        amb_dot(px, py, 256, 0xFFE2C0u, (65536 - u) * 220 >> 16);
    }
}

/* ===================================================================================================
   9 Regenglas: rain on dark wet glass; distant lights at the horizon, their long reflections, and
   drops landing in slowly widening elliptical rings */

static void amb_regenglas(uint32_t ms) {
    static const AmbStop sky[] = {{0, 0x09081Au}, {100, 0x100F30u}, {108, 0x0D1230u}, {271, 0x0B1A34u}};
    static const unsigned lc[6] = {AMB_CORAL, AMB_AMBER, AMB_CYAN, 0x9C86F0u, AMB_PEACH, AMB_MINT};
    static const short lx[6] = {350, 392, 436, 262, 300, 462}, la[6] = {80, 70, 55, 45, 60, 40};
    enum { HZ = 104 };
    int y, wob = amb_ph(ms, 6000u);
    for (int i = 0; i < 6; i++)
        amb_glow(i, lx[i], HZ + 70, 6 + i % 3 * 3, 95);
    for (y = 0; y < 272; y++) {
        amb_grad(sky, 4, y);
        if (y > HZ + 2) {
            int off = (int)((long long)22 * amb_sin(y * AMB_F(0.07) + wob) * (y - HZ) / 1700 >> 15);
            int fade = y < HZ + 12 ? (y - HZ) * 21 : 255;
            for (int i = 0; i < 6; i++)
                amb_glow_row(i, y, lc[i], la[i] * fade / 255, off);
        }
        amb_flush(y);
    }
    for (int x = 150; x < 480; x++) /* far horizon: a faint line and a row of small lights */
        amb_plus(x, HZ + 2, 0x6A6AB0u, 24 * amb_smooth(x, 150, 260) / 255);
    for (int i = 0; i < 26; i++) {
        int x = 170 * 256 + (amb_rnd((unsigned)i, 61) * 305 >> 8), m = amb_rnd((unsigned)i, 62);
        int tw = 205 + (51 * amb_sin(amb_ph(ms, 4000u + (uint32_t)(m * 5000 >> 16)) + m * 3) >> 15);
        amb_dot(x, HZ * 256 + 128 - (m * 3 >> 8), AMB_P(0.8), lc[i % 6], (60 + (120 * m >> 16)) * tw >> 8);
    }
    for (int i = 0; i < 6; i++)
        amb_dot(lx[i] * 256, HZ * 256, AMB_P(1.1), lc[i], 200);
    for (int s = 0; s < 8; s++) { /* drops; u is the phase since landing in Q16 */
        unsigned us = (unsigned)s;
        uint32_t P = 6500u + (uint32_t)(amb_rnd(us, 71) * 5500 >> 16), tt = ms + (uint32_t)(amb_rnd(us, 72) * (int)P >> 16);
        unsigned c = tt / P;
        int u = (int)((uint64_t)(tt % P) * 65536 / P);
        int dx = 24 * 256 + (amb_rnd(c, us + 100) * 432 >> 8), q = amb_isqrt((unsigned)amb_rnd(c, us + 200) << 16);
        int dy = 122 * 256 + (q * 140 >> 8), sc = 102 + ((dy - 122 * 256) * 154 / (140 * 256));
        unsigned col = amb_mix(0xBFEFFFu, lc[(c + us) % 6], 90);
        if (u < 4588) {
            int b = 256 - u * 256 / 4588;
            amb_dot(dx, dy, 256, 0xE6F6FFu, 200 * b >> 8);
            amb_dot(dx, dy, 1024, col, 50 * b >> 8);
        }
        for (int k = 0; k < 3; k++) {
            int uu = u - 6554 * k;
            if (uu <= 0)
                continue;
            uu = uu * 256 / (256 - 26 * k); /* stretch the remaining time to 0..65536 */
            uu = uu > 65536 ? 65536 : uu;
            int v = 65536 - uu, r = sc * 62 * (65536 - (int)((long long)v * v >> 16)) >> 16, ry = r * 3 / 10;
            int fade = (int)((long long)v * v >> 24) * (k == 0 ? 256 : k == 1 ? 154 : 90) >> 8;
            int n = r * 7 / 2560;
            n = n < 20 ? 20 : n > 90 ? 90 : n;
            int px = 0, py = 0;
            for (int i = 0; i <= n; i++) {
                int th = i * 65536 / n, x = dx + amb_m15(r, amb_cos(th)), yy = dy + amb_m15(ry, amb_sin(th));
                if (i) {
                    int front = amb_sin(th - 32768 / n);
                    int a = fade * (front > 0 ? 150 + (50 * front >> 15) : 80 + (50 * front >> 15)) >> 8;
                    amb_seg(px, py, x, yy, col, a, a, 30);
                }
                px = x;
                py = yy;
            }
        }
    }
}

/* ---- API ----------------------------------------------------------------------------------------- */

static const char *amb_name(int scene) {
    static const char *const names[AMB_SCENES] = {"Orbit",    "Relief",    "Aurora", "Lichtlinie", "Sternbahnen",
                                                  "Gezeiten", "Dämmerung", "Pendel", "Glut",       "Regenglas"};
    scene %= AMB_SCENES;
    if (scene < 0)
        scene += AMB_SCENES;
    return names[scene];
}

/* With reduce-motion each scene holds a fixed, representative moment. */
static void ambient_scene(int scene, uint32_t ms) {
    static const unsigned char calm[AMB_SCENES][2] = {{80, 140}, {110, 150}, {90, 150}, {80, 150}, {90, 160},
                                                      {60, 120}, {70, 140},  {80, 150}, {70, 150}, {70, 150}};
    scene %= AMB_SCENES;
    if (scene < 0)
        scene += AMB_SCENES;
    if (D.reduce_motion)
        ms = scene == 7 ? 125000u : 40000u;
    amb_begin(calm[scene][0], calm[scene][1]);
    switch (scene) {
    case 0:
        amb_orbit(ms);
        break;
    case 1:
        amb_relief(ms);
        break;
    case 2:
        amb_aurora(ms);
        break;
    case 3:
        amb_lichtlinie(ms);
        break;
    case 4:
        amb_sternbahnen(ms);
        break;
    case 5:
        amb_gezeiten(ms);
        break;
    case 6:
        amb_daemmerung(ms);
        break;
    case 7:
        amb_pendel(ms);
        break;
    case 8:
        amb_glut(ms);
        break;
    default:
        amb_regenglas(ms);
        break;
    }
}

/* Thumbnail: a gradient swatch with the scene's signature drawn in light, clipped to the rect. */
static void ambient_scene_mini(int scene, int x, int y, int w, int h, uint32_t ms) {
    static const unsigned sw[AMB_SCENES][3] = {
        {0x0B0A22u, 0x1E1640u, 0x0F1A34u}, {0x09081Au, 0x1A1742u, 0x33204Eu}, {0x07061Au, 0x0E2A3Au, 0x070818u},
        {0x09081Au, 0x0C1028u, 0x0F1A38u}, {0x0A0920u, 0x0D0E2Cu, 0x1A1838u}, {0x0A0920u, 0x2B4E92u, 0x8A6E70u},
        {0x0E0B26u, 0x5A2A4Eu, 0x120D28u}, {0x09081Au, 0x1E1640u, 0x0C0C26u}, {0x09081Au, 0x1A0F26u, 0x5A2420u},
        {0x0A0920u, 0x0E1332u, 0x0B1A34u}};
    static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    if (w <= 0 || h <= 0)
        return;
    scene %= AMB_SCENES;
    if (scene < 0)
        scene += AMB_SCENES;
    amb_begin(0, 0);
    amb_zone = 0;
    amb_cx0 = x < 0 ? 0 : x;
    amb_cy0 = y < 0 ? 0 : y;
    amb_cx1 = x + w > W ? W : x + w;
    amb_cy1 = y + h > H ? H : y + h;
    if (D.reduce_motion)
        ms = 40000u;
    for (int j = amb_cy0; j < amb_cy1; j++) {
        int t = (j - y) * 512 / h, f = t & 255;
        unsigned a = t < 256 ? sw[scene][0] : sw[scene][1], b = t < 256 ? sw[scene][1] : sw[scene][2];
        int r0 = (int)(a >> 16 & 255u) * 256 + ((int)(b >> 16 & 255u) - (int)(a >> 16 & 255u)) * f;
        int g0 = (int)(a >> 8 & 255u) * 256 + ((int)(b >> 8 & 255u) - (int)(a >> 8 & 255u)) * f;
        int b0 = (int)(a & 255u) * 256 + ((int)(b & 255u) - (int)(a & 255u)) * f;
        for (int i = amb_cx0; i < amb_cx1; i++) {
            int d = bay[j & 3][i & 3] * 16 + 8;
            surface[(H - 1 - j) * W + W - 1 - i] = amb_px8(r0 + d, g0 + d, b0 + d);
        }
    }
    int X0 = x * 256, Y0 = y * 256, fw = w * 256, fh = h * 256, px = 0, py = 0;
    switch (scene) {
    case 0:
        for (int i = 0; i <= 64; i++) {
            int th = i * 1024, ex = X0 + fw * 55 / 100 + amb_m15(fw * 36 / 100, amb_cos(th)),
                ey = Y0 + fh * 55 / 100 + amb_m15(fh * 13 / 100, amb_sin(th));
            if (i)
                amb_seg(px, py, ex, ey, AMB_AMBER, 140, 140, 30);
            px = ex;
            py = ey;
        }
        amb_dot(X0 + fw * 55 / 100, Y0 + fh * 55 / 100, fh * 16 / 100, AMB_CORAL, 120);
        break;
    case 1:
    case 5: {
        static const unsigned lc[4] = {0xA08CF4u, 0x86D4FFu, AMB_MINT, AMB_CORAL};
        int ph = amb_ph(ms, 60000u);
        for (int k = 0; k < 4; k++)
            for (int i = 0; i <= 40; i++) {
                int ex = X0 + fw * i / 40,
                    ey = Y0 + fh * (35 + 15 * k) / 100 + amb_m15(fh * 6 / 100, amb_sin(i * AMB_F(1.3) / 40 + k * AMB_F(0.2) + ph));
                if (i)
                    amb_seg(px, py, ex, ey, lc[k], 150, 150, 20);
                px = ex;
                py = ey;
            }
        break;
    }
    case 2:
    case 3: {
        int ph = amb_ph(ms, 80000u);
        for (int i = 0; i <= 48; i++) {
            int ex = X0 + fw * i / 48,
                ey = Y0 + fh * (2880 - 10 * i) / 4800 + amb_m15(fh * 12 / 100, amb_sin(i * AMB_F(1.1) / 48 + ph));
            unsigned c = scene == 2 ? AMB_MINT : amb_mix(AMB_CYAN, AMB_AMBER, i * 256 / 48);
            if (i)
                amb_seg(px, py, ex, ey, c, 200, 200, 120);
            px = ex;
            py = ey;
        }
        break;
    }
    case 4:
        for (int k = 0; k < 6; k++)
            for (int i = 0; i <= 16; i++) {
                int r = fh * (40 + 22 * k) / 100,
                    th = AMB_F(0.2) + k * AMB_F(0.04) + i * AMB_F(0.08) / 16 + amb_ph(ms, 1080000u);
                int ex = X0 + fw * 9 / 10 + amb_m15(r, amb_cos(th)), ey = Y0 - fh * 15 / 100 + amb_m15(r, amb_sin(th));
                if (i)
                    amb_seg(px, py, ex, ey, k == 2 ? AMB_CORAL : AMB_STAR, i * 9, (i + 1) * 9, 0);
                px = ex;
                py = ey;
            }
        break;
    case 6: {
        int hy = fh * 66 / 100;
        amb_dot(X0 + fw * 6 / 10, Y0 + fh * 62 / 100, fh * 12 / 100, AMB_AMBER, 230);
        amb_dot(X0 + fw * 6 / 10, Y0 + fh * 62 / 100, fh * 4 / 10, AMB_EMBER, 60);
        amb_seg(X0, Y0 + hy, X0 + fw, Y0 + hy, AMB_PEACH, 90, 90, 0);
        box(x, y + (hy >> 8) + 1, w, h - (hy >> 8) - 1, 0x120D28u);
        for (int k = 0; k < 4; k++) {
            int ly = Y0 + fh * (74 + 7 * k) / 100;
            amb_seg(X0 + fw * (480 + 25 * k) / 1000, ly, X0 + fw * (720 - 25 * k) / 1000, ly, AMB_CORAL, 140 - 25 * k,
                    140 - 25 * k, 0);
        }
        break;
    }
    case 7:
        for (int i = 0; i <= 300; i++) { /* t = i / 40 */
            int e = amb_g2[i * 112 / 1000];  /* exp(-0.07 t) */
            int ex = X0 + fw / 2 + amb_m15((int)((long long)fw * 3 / 10 * e >> 16), amb_sin(i * 65536 / 20)),
                ey = Y0 + fh / 2 + amb_m15((int)((long long)fh * 36 / 100 * e >> 16), amb_sin(i * AMB_F(3.01) / 40 + AMB_F(0.2)));
            if (i)
                amb_seg(px, py, ex, ey, amb_mix(AMB_CORAL, AMB_CYAN, i * 256 / 300), 70, 70, 0);
            px = ex;
            py = ey;
        }
        break;
    case 8:
        for (int i = 0; i < 9; i++) {
            int u = amb_ph(ms + (uint32_t)i * 1300u, 12000u);
            amb_dot(X0 + fw * (20 + 8 * i) / 100, Y0 + fh * 95 / 100 - (int)((long long)fh * 8 / 10 * u >> 16), 256, AMB_AMBER,
                    220 * (65536 - u) >> 16);
        }
        break;
    default:
        for (int k = 0; k < 2; k++)
            for (int i = 0; i <= 40; i++) {
                int r = fw * (12 + 10 * k) / 100, th = i * 65536 / 40;
                int ex = X0 + fw * 55 / 100 + amb_m15(r, amb_cos(th)), ey = Y0 + fh * 65 / 100 + amb_m15(r * 3 / 10, amb_sin(th));
                if (i)
                    amb_seg(px, py, ex, ey, 0xBFEFFFu, 150 - 60 * k, 150 - 60 * k, 20);
                px = ex;
                py = ey;
            }
        break;
    }
    amb_begin(80, 150);
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
